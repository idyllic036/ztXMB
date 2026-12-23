/* The file manager in the Game column. media.c reads and lists the folders;
 * this is what can be done with the files, through zrn-files. */
#ifndef ZRN_XMB_FILES_H
#define ZRN_XMB_FILES_H
#include "media.h"
void files_add_entry(Level *l);                            /* "File Manager" */
/* For media.c, in columns of MEDIA_FILES and MEDIA_FOLDERS: */
void files_item(Item *it, guint64 size);                   /* what an entry does */
void files_note(Level *l, MediaKind k, const char *folder); /* the same for the last item, a note */
void files_add_paste(Level *l, const char *folder);        /* "Copy Here" */
bool files_is_source(MediaKind k, const char *path);       /* it cannot be put into itself */
#endif
