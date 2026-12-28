/* The Wayland side: outputs, layer surfaces, input, frame callbacks. */
#ifndef ZRN_XMB_WL_H
#define ZRN_XMB_WL_H
#include <stdbool.h>
#include <glib.h>
int wl_run(bool boot);

/* ---- display settings (zrn-xmb-comp only) ----
 * One display as reported by the compositor. `modes` is the raw
 * "WxH@REFRESH[,preferred]..." list, as sent on the wire. */
typedef struct {
    char *name, *make, *model, *modes;
    int w, h, refresh; /* current mode */
    int rotation;      /* degrees clockwise */
    bool primary;
} DisplayInfo;
typedef void (*DisplayDone)(GPtrArray *infos, void *user);
bool display_available(void);
/* Asynchronous: done runs once, from the Wayland event loop. */
void display_query(DisplayDone done, void *user);
/* primary: 1 set, 2 clear, 0 leave. mode: "auto", "keep" or "WxH@Hz".
 * rotation: -1 keep, else 0/90/180/270. */
void display_set(const char *name, const char *mode, int rotation, int primary);
void displays_changed(void); /* the compositor applied a change */
#endif
