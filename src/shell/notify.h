/* On-screen message in the top right corner, as the PS3 shows them. */
#ifndef ZRN_XMB_NOTIFY_H
#define ZRN_XMB_NOTIFY_H
#include <stdbool.h>
void notify(const char *icon, const char *text);
bool notify_active(void);   /* something is on the screen: keep drawing */
void notify_draw(int w, int h, float s);
#endif
