/* Looking for games on a drive, and choosing which of them to add. */
#ifndef ZRN_XMB_GAMESCAN_H
#define ZRN_XMB_GAMESCAN_H
#include <stdbool.h>
bool gamescan_available(void);
bool gamescan_busy(void);
void gamescan_new(const char *path, const char *name); /* a drive has come: search in the background */
void gamescan_ask(const char *path, const char *name); /* the user wants to search it now */
void gamescan_gone(const char *path);                  /* the drive is gone, or will be */
#endif
