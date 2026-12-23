/* One connector, one CRTC, one dumb buffer. No GBM, no GL. */
#ifndef ZRN_LOG_KMS_H
#define ZRN_LOG_KMS_H

#include <stdbool.h>
#include <stdint.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "screen.h"

struct kms {
	int fd;
	uint32_t connector, crtc, plane; /* plane 0: legacy interface */
	char name[32];  /* "eDP-1" */
	char gpu[256];  /* sysfs directory of the GPU */
	drmModeModeInfo mode, preferred;
	uint32_t handle, fb, mode_blob;
	int pitch;
	uint64_t size;
	uint8_t *pixels;
	bool lit, no_dirty;
	struct {
		uint32_t conn_crtc, active, mode_id;
		uint32_t fb, pcrtc, sx, sy, sw, sh, cx, cy, cw, ch;
	} prop;
	struct { uint32_t obj, prop; uint64_t value; } reset[12];
	int resets;
};

/* Takes over `fd`. Does not change what the screen shows. */
bool kms_open(struct kms *k, int fd);
/* 0 or -errno. */
int kms_light(struct kms *k, bool on);
void kms_dirty(struct kms *k, const struct strip_rect *r, int n);
void kms_close(struct kms *k);

#endif
