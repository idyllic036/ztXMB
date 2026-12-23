/* Pictures loaded on worker threads: built-in icons, theme icons, photos. */
#ifndef ZRN_XMB_IMAGES_H
#define ZRN_XMB_IMAGES_H
#include "gfx.h"

typedef enum {
    IMG_NONE,
    IMG_BUILTIN,   /* name from icons.c, or the asset that replaces it */
    IMG_THEME,     /* icon theme name or an absolute path, as in Icon= */
    IMG_PHOTO,     /* picture file */
    IMG_VIDEO,     /* video file: a thumbnail the desktop already cached */
    IMG_WALLPAPER, /* full-screen picture */
} ImgKind;

typedef struct {
    ImgKind kind;
    char *name;
    const char *fallback;
    bool wide;     /* a game's or video's picture: larger box */
} IconRef;

/* Draws ref fitted into a box centred on (cx, cy). While it is
 * loading or when it fails, the built-in icon ref->fallback is drawn. Returns
 * half the drawn width. */
float image_draw_in(const IconRef *ref, float cx, float cy, float bw, float bh, Color c, float glow);
float image_draw(const IconRef *ref, float cx, float cy, float size, Color c, float glow);
void image_draw_builtin(const char *name, float cx, float cy, float size, Color c, float glow);
void image_set_sizes(const float *sizes, int n);
/* A small asset (line, plate, nine-patch) as it is, by manifest role; NULL
 * when there is none. Loaded at first use on the calling thread. */
const Tex *asset_tex(const char *role);
void image_prefetch(const char *const *names, float size);
void image_collect(double now);
/* Wallpaper scaled for a screen whose longer side is px; NULL while loading. */
const Tex *image_wallpaper(const char *path, int px);
int images_loading(void);

/* Finds an icon in the installed themes (icontheme.c). Any thread. */
char *icontheme_find(const char *name, int px);
#endif
