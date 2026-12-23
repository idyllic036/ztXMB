/* Clock, network and battery for the top right corner. */
#ifndef ZRN_XMB_STATUS_H
#define ZRN_XMB_STATUS_H
#include <glib.h>
#include <stdbool.h>
typedef enum { NET_NONE, NET_WIRED, NET_WIFI } NetState;
typedef struct {
    NetState net;
    int battery;          /* percent, -1 = no battery */
    bool charging;
} Status;
extern Status status;
void status_poll(void);                       /* cheap reads from /sys */
/* User-chosen formats; the caller frees. */
char *status_format_date(GDateTime *t);
char *status_format_clock(GDateTime *t);
const char *status_date_order(void);          /* "ymd", "dmy" or "mdy" */
bool status_24h(void);
#endif
