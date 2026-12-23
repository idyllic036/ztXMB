/* The decisions of zrn-xmb-log, free of DRM, journal and D-Bus. */
#ifndef ZRN_LOG_LOGIC_H
#define ZRN_LOG_LOGIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* --- logscreen.conf --- */
struct conf {
	bool enabled, detailed;
	int brightness; /* percent, 1 to 100 */
};
void conf_parse(struct conf *c, const char *text); /* missing or bad: default */
void conf_load(struct conf *c, const char *path);

/* --- which entries, and under which name --- */
bool log_wanted(const char *identifier, int priority, bool detailed);
const char *log_source(const char *identifier);

/* --- thinning: the newest rows of a burst, and how many came before --- */
struct batch {
	uint32_t *cells;
	int cols, cap, head, count;
	unsigned long dropped;
};
bool batch_init(struct batch *b, int cols, int cap);
void batch_finish(struct batch *b);
void batch_clear(struct batch *b);
void batch_push(struct batch *b, const uint32_t *row);
const uint32_t *batch_row(const struct batch *b, int i); /* 0 = oldest */

/* --- backlight --- */
/* Is the device usable for this connector, and how well: 0 = not at all.
 * `device` is where the sysfs link "device" leads, `gpu` the GPU's sysfs
 * directory, `connector` for example "eDP-1". */
int light_score(const char *name, const char *type, const char *device,
	const char *gpu, const char *connector);
/* The best device below `root` (/sys/class/backlight). */
bool light_pick(const char *root, const char *gpu, const char *connector,
	char *name, size_t size);
int light_raw(int percent, int max); /* never 0 */

/* --- mode --- */
struct mode {
	int width, height, mhz;
	bool preferred, interlaced;
};
/* The preferred size at the lowest rate from 48 Hz up; -1 without modes. */
int mode_pick(const struct mode *m, int n);

#endif
