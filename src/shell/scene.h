/* One frame: background, menu, start-up layers. */
#ifndef ZRN_XMB_SCENE_H
#define ZRN_XMB_SCENE_H
#include <stdbool.h>
bool scene_init(bool boot);
void scene_step(double now);              /* moves everything to that time */
/* menu: false on secondary outputs, which only show the background. */
void scene_draw(int w, int h, bool menu);
bool scene_visible(void);                 /* false: nothing to draw at all */
void scene_button(int button, bool repeat); /* input, with the boot lock */
#include "pages.h"
bool scene_typing(void);                  /* keys go to scene_type() instead */
void scene_type(EditKey k, const char *text, bool repeat);
#endif
