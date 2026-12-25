/* External drives, from "zrn-drives watch". */
#ifndef ZRN_XMB_DRIVES_H
#define ZRN_XMB_DRIVES_H
#include "media.h"
void drives_init(void);
/* An item "USB Device (NAME)" for each; it opens the drive in the browser for that kind. */
void drives_add_items(Level *l, MediaKind k);
bool drives_readonly(const char *path);       /* it is on a drive that cannot be written to */
/* For something on the drive with this name that is not there (yet): */
typedef enum { DRIVE_AWAY, DRIVE_SEARCHING, DRIVE_FAILED } DriveState;
/* id: of the partition, may be empty; then the name counts. why: only for FAILED. */
DriveState drives_state(const char *id, const char *name, const char **why);
char *drives_title(const char *name);         /* "USB Device (NAME)"; g_free */
#endif
