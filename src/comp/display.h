/* XMB-only display preferences: ~/.config/zrn-xmb/display.conf.
 *
 * Deliberately separate from outputs.conf (system rules, by make/model)
 * and from every other desktop environment's configuration: changing a
 * display from the XMB menu writes here and nowhere else. With no entry
 * for an output, the compositor inherits what it already did -- an
 * outputs.conf rule, else the EDID-preferred mode at its highest rate. */
#ifndef ZRN_XMB_COMP_DISPLAY_H
#define ZRN_XMB_COMP_DISPLAY_H

#include <stdbool.h>

struct display_pref {
	char *name;
	char *mode; /* NULL = auto, "keep" handled by callers, else "WxH@Hz" */
	int rotation; /* degrees clockwise, -1 = unset */
};

void display_init(void);
void display_finish(void);
const struct display_pref *display_find(const char *name);
const char *display_primary(void);
/* mode: "auto" or "WxH@Hz"; rotation: -1 to keep, else 0/90/180/270.
 * primary: 1 set this one, 2 clear the primary, 0 leave it. */
void display_set(const char *name, const char *mode, int rotation, int primary);
void display_clear_all(void);

#endif
