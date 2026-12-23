/* The start-up sequence: chime, logo, hand-over to the menu. */
#ifndef ZRN_XMB_BOOT_H
#define ZRN_XMB_BOOT_H
#include <stdbool.h>
void boot_init(bool play);     /* false: straight to a short fade-in */
void boot_step(void);
bool boot_locked(void);        /* input only skips the sequence */
void boot_skip(void);
float boot_background(void);   /* 0 black .. 1 normal background */
float boot_menu(void);         /* opacity of the menu */
void boot_draw(int w, int h);  /* the logo layers */
/* True once per login session (marker file in XDG_RUNTIME_DIR). */
bool boot_first_time(void);
#endif
