/* Photo, Music and Video: the user's folders. */
#ifndef ZRN_XMB_MEDIA_H
#define ZRN_XMB_MEDIA_H
#include "ui.h"
typedef enum { MEDIA_PHOTO, MEDIA_MUSIC, MEDIA_VIDEO, MEDIA_GAME, MEDIA_COUNT } MediaKind;
void media_root(MediaKind k, Level *l);       /* items of the XDG folder */
void media_refresh(void);                     /* read the folders again */
/* A folder browser for choosing a file; fn gets the path. */
void media_pick(MediaKind k, const char *title, const char *dir, PanelFn fn);
char *format_size(guint64 bytes);
char *format_time(gint64 unix_time);
#endif
