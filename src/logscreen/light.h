/* The panel's backlight, set through logind. */
#ifndef ZRN_LOG_LIGHT_H
#define ZRN_LOG_LIGHT_H

#include <stdbool.h>
#include <systemd/sd-bus.h>

struct light {
	sd_bus *bus;    /* NULL without D-Bus */
	char name[128]; /* "" without a backlight */
	int max;
	int before;     /* value to put back; -1 while we changed nothing */
	bool warned;
	bool *resumed;  /* set when the machine woke up */
};

/* Never fails; without a bus or a backlight the calls do nothing. */
void light_open(struct light *l, const char *gpu, const char *connector,
	bool *resumed);
/* percent 0 = as dark as it gets. Does not wait. */
void light_set(struct light *l, int percent);
/* Put the old value back and wait for it, at most half a second. With `keep`
 * the note about it stays, for light_restore_note() later. */
void light_close(struct light *l, bool keep);
/* For "zrn-xmb-log --restore-backlight": after a crash or a dark panel. */
int light_restore_note(void);

/* $XDG_RUNTIME_DIR/NAME */
bool runtime_path(char *out, size_t size, const char *name);

#endif
