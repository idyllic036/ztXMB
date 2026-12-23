/* The start-up sequence: chime, logo, hand-over to the menu. */
#ifndef ZRN_XMB_BOOT_H
#define ZRN_XMB_BOOT_H
#include <stdbool.h>
void boot_init(bool play);     /* false: straight to a short fade-in */
/* The background can be drawn. Until then all stays black and no time passes. */
void boot_ready(void);
void boot_drawn(void);         /* it was, once: the first time takes longer */
void boot_step(void);
bool boot_locked(void);        /* the menu is not shown yet: no input */
void boot_skip(void);
float boot_background(void);   /* 0 black .. 1 normal background */
/* The ribbon's own way from black: how far from preset coldboot1 to
 * coldboot2 and from there to the time of day. False: not in use. */
bool boot_presets(float mix[2]);
float boot_menu(void);         /* opacity of the menu */
void boot_draw(int w, int h);  /* the logo layers */
/* True once per login session (marker file in XDG_RUNTIME_DIR). */
bool boot_first_time(void);
#endif
