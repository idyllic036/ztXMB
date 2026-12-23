/* Photo, Music and Video: the user's folders. */
#ifndef ZRN_XMB_MEDIA_H
#define ZRN_XMB_MEDIA_H
#include "ui.h"
typedef enum {
    MEDIA_PHOTO, MEDIA_MUSIC, MEDIA_VIDEO, MEDIA_GAME,
    MEDIA_FILES,    /* everything that is not hidden: the file manager */
    MEDIA_FOLDERS,  /* only folders: a destination is chosen */
    MEDIA_COUNT
} MediaKind;
void media_root(MediaKind k, Level *l);       /* items of the XDG folder */
void media_refresh(void);                     /* read the folders again */
void media_push(MediaKind k, const char *path, const char *title); /* opens a folder */
/* A folder browser for choosing a file; fn gets the path. */
void media_pick(MediaKind k, const char *title, const char *dir, PanelFn fn);
/* The folder of an open column, or NULL. */
const char *media_level_path(const Level *l);
/* Reads this folder again, in every kind in which it was read before. The cursor goes to
 * the entry called select, if that is not NULL. */
void media_reload(const char *path, const char *select);
void media_forget(const char *path);          /* drops what was read in and below it */
bool path_inside(const char *path, const char *root); /* or root itself */
typedef void (*MediaEach)(const char *name, const char *path, bool dir, guint64 size, void *user);
void media_each(const char *path, MediaEach fn, void *user); /* as listed in the file manager */
/* By extension: photo, music, video, game, or MEDIA_FILES for all others. */
MediaKind media_kind(const char *name);
void media_open(const char *path, int kind);  /* these are PanelFn */
void media_info(const char *path, int unused);
void media_sort_panel(const char *unused, int kind);
char *media_name(const char *path);           /* last part, fit to be shown; g_free */
char *format_size(guint64 bytes);
char *format_time(gint64 unix_time);
#endif
