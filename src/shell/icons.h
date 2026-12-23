/* The shell's own icons: simple shapes on a 64x64 grid, given their glossy
 * look by images.c. Original artwork, used when no asset replaces them. */
#ifndef ZRN_XMB_ICONS_H
#define ZRN_XMB_ICONS_H
#include <stdbool.h>
const char *icon_svg(const char *name);    /* SVG body or NULL */
const char *icon_role(const char *name);   /* role in the asset manifest or NULL */
/* Small marks fill their box; pictures keep the border of the 128x128 ones. */
bool icon_is_mark(const char *name);
#endif
