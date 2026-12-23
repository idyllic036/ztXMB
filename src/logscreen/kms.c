#include "kms.h"

#include <drm_fourcc.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include "logic.h"

static uint32_t find_prop(int fd, uint32_t obj, uint32_t type,
		const char *name, uint64_t *value) {
	uint32_t id = 0;
	drmModeObjectProperties *all = drmModeObjectGetProperties(fd, obj, type);
	for (uint32_t i = 0; all && i < all->count_props && !id; i++) {
		drmModePropertyRes *p = drmModeGetProperty(fd, all->props[i]);
		if (p && !strcmp(p->name, name)) {
			id = p->prop_id;
			if (value) {
				*value = all->prop_values[i];
			}
		}
		drmModeFreeProperty(p);
	}
	drmModeFreeObjectProperties(all);
	return id;
}

static bool find_plane(struct kms *k) {
	drmModePlaneRes *res = drmModeGetPlaneResources(k->fd);
	for (uint32_t i = 0; res && i < res->count_planes && !k->plane; i++) {
		uint64_t type = 0;
		if (find_prop(k->fd, res->planes[i], DRM_MODE_OBJECT_PLANE, "type",
				&type) && type == DRM_PLANE_TYPE_PRIMARY) {
			k->plane = res->planes[i];
		}
	}
	drmModeFreePlaneResources(res);
	return k->plane != 0;
}

/* Picture settings that the previous user of the CRTC may have left. */
static void find_resets(struct kms *k) {
	static const struct { const char *name; bool crtc; uint64_t value; } all[] = {
		{"GAMMA_LUT", true, 0}, {"DEGAMMA_LUT", true, 0}, {"CTM", true, 0},
		{"VRR_ENABLED", true, 0},
		{"rotation", false, DRM_MODE_ROTATE_0}, {"alpha", false, 0xffff},
		{"IN_FENCE_FD", false, (uint64_t)-1},
	};
	for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++) {
		uint32_t obj = all[i].crtc ? k->crtc : k->plane;
		uint32_t id = find_prop(k->fd, obj, all[i].crtc ? DRM_MODE_OBJECT_CRTC :
			DRM_MODE_OBJECT_PLANE, all[i].name, NULL);
		if (id) {
			k->reset[k->resets].obj = obj;
			k->reset[k->resets].prop = id;
			k->reset[k->resets++].value = all[i].value;
		}
	}
}

static bool find_props(struct kms *k) {
	struct { uint32_t *id, obj, type; const char *name; } want[] = {
		{&k->prop.conn_crtc, k->connector, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID"},
		{&k->prop.active, k->crtc, DRM_MODE_OBJECT_CRTC, "ACTIVE"},
		{&k->prop.mode_id, k->crtc, DRM_MODE_OBJECT_CRTC, "MODE_ID"},
		{&k->prop.fb, k->plane, DRM_MODE_OBJECT_PLANE, "FB_ID"},
		{&k->prop.pcrtc, k->plane, DRM_MODE_OBJECT_PLANE, "CRTC_ID"},
		{&k->prop.sx, k->plane, DRM_MODE_OBJECT_PLANE, "SRC_X"},
		{&k->prop.sy, k->plane, DRM_MODE_OBJECT_PLANE, "SRC_Y"},
		{&k->prop.sw, k->plane, DRM_MODE_OBJECT_PLANE, "SRC_W"},
		{&k->prop.sh, k->plane, DRM_MODE_OBJECT_PLANE, "SRC_H"},
		{&k->prop.cx, k->plane, DRM_MODE_OBJECT_PLANE, "CRTC_X"},
		{&k->prop.cy, k->plane, DRM_MODE_OBJECT_PLANE, "CRTC_Y"},
		{&k->prop.cw, k->plane, DRM_MODE_OBJECT_PLANE, "CRTC_W"},
		{&k->prop.ch, k->plane, DRM_MODE_OBJECT_PLANE, "CRTC_H"},
	};
	for (size_t i = 0; i < sizeof(want) / sizeof(*want); i++) {
		*want[i].id = find_prop(k->fd, want[i].obj, want[i].type,
			want[i].name, NULL);
		if (!*want[i].id) {
			return false;
		}
	}
	find_resets(k);
	return true;
}

static bool pick_mode(struct kms *k, const drmModeConnector *c) {
	struct mode *m = calloc(c->count_modes + 1, sizeof(*m));
	if (!m || c->count_modes < 1) {
		free(m);
		return false;
	}
	int preferred = 0;
	for (int i = c->count_modes - 1; i >= 0; i--) {
		const drmModeModeInfo *d = &c->modes[i];
		m[i] = (struct mode){d->hdisplay, d->vdisplay,
			d->htotal && d->vtotal ? (int)(d->clock * 1000000LL / d->htotal /
				d->vtotal) : (int)d->vrefresh * 1000,
			d->type & DRM_MODE_TYPE_PREFERRED,
			d->flags & DRM_MODE_FLAG_INTERLACE};
		preferred = m[i].preferred ? i : preferred;
	}
	k->mode = c->modes[mode_pick(m, c->count_modes)];
	k->preferred = c->modes[preferred];
	free(m);
	return true;
}

/* A lease shows only what was leased. On a whole device, for tests, take the
 * first connected one. */
static bool find_outputs(struct kms *k) {
	drmModeRes *res = drmModeGetResources(k->fd);
	if (!res) {
		fprintf(stderr, "zrn-xmb-log: no DRM resources: %s\n", strerror(errno));
		return false;
	}
	for (int i = 0; i < res->count_connectors && !k->connector; i++) {
		drmModeConnector *c = drmModeGetConnector(k->fd, res->connectors[i]);
		if (c && c->connection == DRM_MODE_CONNECTED && pick_mode(k, c)) {
			const char *type = drmModeGetConnectorTypeName(c->connector_type);
			k->connector = c->connector_id;
			snprintf(k->name, sizeof(k->name), "%s-%u", type ? type : "Unknown",
				c->connector_type_id);
		}
		drmModeFreeConnector(c);
	}
	k->crtc = res->count_crtcs ? res->crtcs[0] : 0;
	drmModeFreeResources(res);
	if (!k->connector || !k->crtc) {
		fprintf(stderr, "zrn-xmb-log: no connected display in the lease\n");
		return false;
	}
	return true;
}

static bool make_buffer(struct kms *k) {
	int w = k->mode.hdisplay, h = k->mode.vdisplay;
	uint32_t pitch;
	uint64_t offset;
	if (drmModeCreateDumbBuffer(k->fd, w, h, 32, 0, &k->handle, &pitch,
			&k->size)) {
		fprintf(stderr, "zrn-xmb-log: no buffer: %s\n", strerror(errno));
		return false;
	}
	k->pitch = pitch;
	if (drmModeAddFB2(k->fd, w, h, DRM_FORMAT_XRGB8888,
			(uint32_t[4]){k->handle}, (uint32_t[4]){pitch}, (uint32_t[4]){0},
			&k->fb, 0) &&
			drmModeAddFB(k->fd, w, h, 24, 32, pitch, k->handle, &k->fb)) {
		fprintf(stderr, "zrn-xmb-log: no framebuffer: %s\n", strerror(errno));
		return false;
	}
	if (drmModeMapDumbBuffer(k->fd, k->handle, &offset)) {
		return false;
	}
	void *map = mmap(NULL, k->size, PROT_READ | PROT_WRITE, MAP_SHARED, k->fd,
		offset);
	if (map == MAP_FAILED) {
		fprintf(stderr, "zrn-xmb-log: cannot map: %s\n", strerror(errno));
		return false;
	}
	k->pixels = map;
	memset(map, 0, k->size);
	return true;
}

bool kms_open(struct kms *k, int fd) {
	*k = (struct kms){.fd = fd};
	struct stat st;
	char link[64], path[PATH_MAX];
	if (fstat(fd, &st) == 0) {
		snprintf(link, sizeof(link), "/sys/dev/char/%u:%u/device",
			major(st.st_rdev), minor(st.st_rdev));
		if (realpath(link, path) && strlen(path) < sizeof(k->gpu)) {
			strcpy(k->gpu, path);
		}
	}
	bool atomic = !drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) &&
		!drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1);
	if (!find_outputs(k)) {
		return false;
	}
	if (atomic && !(find_plane(k) && find_props(k))) {
		k->plane = 0;
	}
	return make_buffer(k);
}

static int commit(struct kms *k, bool on, bool resets) {
	drmModeAtomicReq *q = drmModeAtomicAlloc();
	if (!q) {
		return -ENOMEM;
	}
	int w = k->mode.hdisplay, h = k->mode.vdisplay;
	const struct { uint32_t obj, prop; uint64_t value; } set[] = {
		{k->connector, k->prop.conn_crtc, on ? k->crtc : 0},
		{k->crtc, k->prop.mode_id, on ? k->mode_blob : 0},
		{k->crtc, k->prop.active, on},
		{k->plane, k->prop.fb, on ? k->fb : 0},
		{k->plane, k->prop.pcrtc, on ? k->crtc : 0},
		{k->plane, k->prop.sx, 0}, {k->plane, k->prop.sy, 0},
		{k->plane, k->prop.sw, on ? (uint64_t)w << 16 : 0},
		{k->plane, k->prop.sh, on ? (uint64_t)h << 16 : 0},
		{k->plane, k->prop.cx, 0}, {k->plane, k->prop.cy, 0},
		{k->plane, k->prop.cw, on ? w : 0}, {k->plane, k->prop.ch, on ? h : 0},
	};
	bool ok = true;
	for (size_t i = 0; i < sizeof(set) / sizeof(*set); i++) {
		ok &= drmModeAtomicAddProperty(q, set[i].obj, set[i].prop,
			set[i].value) >= 0;
	}
	for (int i = 0; i < k->resets && on && resets; i++) {
		ok &= drmModeAtomicAddProperty(q, k->reset[i].obj, k->reset[i].prop,
			k->reset[i].value) >= 0;
	}
	int r = ok ? drmModeAtomicCommit(k->fd, q, DRM_MODE_ATOMIC_ALLOW_MODESET,
		NULL) : -ENOMEM;
	drmModeAtomicFree(q);
	return r;
}

static int set_mode(struct kms *k) {
	int r = -EINVAL;
	if (k->plane) {
		if (k->mode_blob) {
			drmModeDestroyPropertyBlob(k->fd, k->mode_blob);
			k->mode_blob = 0;
		}
		if (!drmModeCreatePropertyBlob(k->fd, &k->mode, sizeof(k->mode),
				&k->mode_blob)) {
			r = commit(k, true, true);
			if (r == -EINVAL) {
				r = commit(k, true, false);
			}
		}
	}
	if (r && r != -EACCES && r != -EPERM) {
		r = drmModeSetCrtc(k->fd, k->crtc, k->fb, 0, 0, &k->connector, 1,
			&k->mode);
	}
	return r;
}

int kms_light(struct kms *k, bool on) {
	int r;
	if (on) {
		r = set_mode(k);
		if (r && r != -EACCES && r != -EPERM &&
				memcmp(&k->mode, &k->preferred, sizeof(k->mode)) &&
				k->mode.hdisplay == k->preferred.hdisplay &&
				k->mode.vdisplay == k->preferred.vdisplay) {
			k->mode = k->preferred;
			r = set_mode(k);
		}
	} else {
		r = k->plane ? commit(k, false, false) : -EINVAL;
		if (r && r != -EACCES && r != -EPERM) {
			r = drmModeSetCrtc(k->fd, k->crtc, 0, 0, 0, NULL, 0, NULL);
		}
	}
	if (!r) {
		k->lit = on;
	}
	return r;
}

void kms_dirty(struct kms *k, const struct strip_rect *r, int n) {
	drmModeClip clip[64];
	if (k->no_dirty || !n) {
		return;
	}
	if (n > 64) {
		clip[0] = (drmModeClip){0, r[0].y1, k->mode.hdisplay, r[n - 1].y2};
		n = 1;
	} else {
		for (int i = 0; i < n; i++) {
			clip[i] = (drmModeClip){r[i].x1, r[i].y1, r[i].x2, r[i].y2};
		}
	}
	int e = drmModeDirtyFB(k->fd, k->fb, clip, n);
	/* These drivers scan the buffer out directly. */
	k->no_dirty = e == -ENOSYS || e == -EINVAL || e == -EOPNOTSUPP;
}

void kms_close(struct kms *k) {
	if (k->lit) {
		kms_light(k, false); /* fails without DRM master: then it is not ours */
	}
	if (k->pixels) {
		munmap(k->pixels, k->size);
	}
	if (k->fb) {
		drmModeRmFB(k->fd, k->fb);
	}
	if (k->handle) {
		drmModeDestroyDumbBuffer(k->fd, k->handle);
	}
	close(k->fd);
	*k = (struct kms){.fd = -1};
}
