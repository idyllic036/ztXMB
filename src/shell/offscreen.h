/* Rendering to PNG files without a compositor, for tests. */
#ifndef ZRN_XMB_OFFSCREEN_H
#define ZRN_XMB_OFFSCREEN_H
#include <stdbool.h>
typedef struct { int frames, w, h; const char *out, *script; bool boot; } OffscreenOptions;
int offscreen_run(const OffscreenOptions *o);
#endif
