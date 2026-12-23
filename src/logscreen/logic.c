#include "logic.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* --- configuration -------------------------------------------------------- */

static char *trim(char *s) {
	while (isspace((unsigned char)*s)) {
		s++;
	}
	size_t n = strlen(s);
	while (n && isspace((unsigned char)s[n - 1])) {
		s[--n] = '\0';
	}
	return s;
}

static bool one_of(const char *v, const char *const *list) {
	for (; *list; list++) {
		if (!strcasecmp(v, *list)) {
			return true;
		}
	}
	return false;
}

void conf_parse(struct conf *c, const char *text) {
	static const char *const yes[] = {"true", "on", "yes", "1", NULL};
	static const char *const no[] = {"false", "off", "no", "0", NULL};
	*c = (struct conf){.enabled = true, .brightness = 30};
	while (*text) {
		char line[256];
		size_t n = strcspn(text, "\n");
		snprintf(line, sizeof(line), "%.*s", n > 255 ? 255 : (int)n, text);
		text += n + (text[n] == '\n');
		char *eq = strchr(line, '=');
		if (!eq || *trim(line) == '#') {
			continue;
		}
		*eq = '\0';
		const char *key = trim(line), *val = trim(eq + 1);
		if (!strcmp(key, "enabled")) {
			c->enabled = one_of(val, yes) || (c->enabled && !one_of(val, no));
		} else if (!strcmp(key, "brightness")) {
			char *end;
			long v = strtol(val, &end, 10);
			if (end != val) {
				c->brightness = v < 1 ? 1 : v > 100 ? 100 : (int)v;
			}
		} else if (!strcmp(key, "detail")) {
			c->detailed = !strcasecmp(val, "detailed");
		}
	}
}

void conf_load(struct conf *c, const char *path) {
	char text[8192];
	size_t n = 0;
	FILE *f = fopen(path, "re");
	if (f) {
		n = fread(text, 1, sizeof(text) - 1, f);
		fclose(f);
	}
	text[n] = '\0';
	conf_parse(c, text);
}

/* --- filter --------------------------------------------------------------- */

bool log_wanted(const char *id, int priority, bool detailed) {
	if (!strncmp(id, "zrn-", 4)) {
		return priority <= (detailed ? 7 : 6);
	}
	return priority <= 4;
}

const char *log_source(const char *id) {
	if (!strncmp(id, "zrn-app-", 8) && id[8]) {
		return id + 8;
	}
	return id;
}

/* --- thinning --------------------------------------------------------------- */

bool batch_init(struct batch *b, int cols, int cap) {
	*b = (struct batch){.cols = cols, .cap = cap < 1 ? 1 : cap};
	b->cells = calloc((size_t)cols * b->cap, sizeof(uint32_t));
	return b->cells != NULL;
}

void batch_finish(struct batch *b) {
	free(b->cells);
	b->cells = NULL;
}

void batch_clear(struct batch *b) {
	b->head = b->count = 0;
	b->dropped = 0;
}

void batch_push(struct batch *b, const uint32_t *row) {
	int at;
	if (b->count < b->cap) {
		at = (b->head + b->count++) % b->cap;
	} else {
		at = b->head;
		b->head = (b->head + 1) % b->cap;
		b->dropped++;
	}
	memcpy(b->cells + (size_t)at * b->cols, row, b->cols * sizeof(*row));
}

const uint32_t *batch_row(const struct batch *b, int i) {
	return b->cells + (size_t)((b->head + i) % b->cap) * b->cols;
}

/* --- backlight -------------------------------------------------------------- */

/* The kernel's rule is firmware, then platform, then raw: where a firmware
 * interface is registered, it is the one that works. Firmware devices do not
 * say which panel they mean, but it is always the built-in one. A raw device
 * belongs to a connector (Intel, AMD) or to a GPU (nvidia_0); one that belongs
 * to something else, such as a monitor on DDC/CI, is not ours. */
int light_score(const char *name, const char *type, const char *device,
		const char *gpu, const char *connector) {
	if (!strcmp(type, "firmware")) {
		return strstr(name, "nvidia_wmi_ec") ? 60 : 50;
	}
	if (!strcmp(type, "platform")) {
		return 40;
	}
	if (strcmp(type, "raw") || !*device) {
		return 0;
	}
	/* .../drm/card1/card1-eDP-1 */
	const char *base = strrchr(device, '/');
	base = base ? base + 1 : device;
	const char *dash = strchr(base, '-');
	if (!strncmp(base, "card", 4) && dash) {
		return *connector && !strcmp(dash + 1, connector) ? 30 : 0;
	}
	return *gpu && !strcmp(device, gpu) ? 20 : 0;
}

static void read_word(const char *path, char *out, size_t size) {
	*out = '\0';
	FILE *f = fopen(path, "re");
	if (f) {
		if (fgets(out, size, f)) {
			out[strcspn(out, "\n")] = '\0';
		}
		fclose(f);
	}
}

bool light_pick(const char *root, const char *gpu, const char *connector,
		char *name, size_t size) {
	int best = 0;
	DIR *d = opendir(root);
	if (!d) {
		return false;
	}
	for (struct dirent *e; (e = readdir(d));) {
		if (e->d_name[0] == '.' || strlen(e->d_name) >= size) {
			continue;
		}
		char path[PATH_MAX], type[32], device[PATH_MAX];
		snprintf(path, sizeof(path), "%s/%s/type", root, e->d_name);
		read_word(path, type, sizeof(type));
		snprintf(path, sizeof(path), "%s/%s/device", root, e->d_name);
		if (!realpath(path, device)) {
			*device = '\0';
		}
		int score = light_score(e->d_name, type, device, gpu, connector);
		/* Same score: by name, so that the choice never changes. */
		if (score > best || (score && score == best &&
				strcmp(e->d_name, name) < 0)) {
			best = score;
			snprintf(name, size, "%s", e->d_name);
		}
	}
	closedir(d);
	return best > 0;
}

int light_raw(int percent, int max) {
	long v = ((long)max * percent + 50) / 100;
	return v < 1 ? 1 : v > max ? max : (int)v;
}

/* --- mode ----------------------------------------------------------------------- */

int mode_pick(const struct mode *m, int n) {
	int size = -1, best;
	for (int i = 0; i < n; i++) {
		if (m[i].preferred) {
			size = i;
			break;
		}
		if (size < 0 || (long)m[i].width * m[i].height >
				(long)m[size].width * m[size].height) {
			size = i;
		}
	}
	best = size;
	for (int i = 0; i < n; i++) {
		if (m[i].width == m[size].width && m[i].height == m[size].height &&
				!m[i].interlaced && m[i].mhz >= 48000 &&
				(m[i].mhz < m[best].mhz || m[best].mhz < 48000 ||
				m[best].interlaced)) {
			best = i;
		}
	}
	return best;
}
