/* Date and Time Settings: formats; zone and synchronisation are shown only. */
#include "settings.h"
#include "status.h"
#include "util.h"
#include <string.h>

static void set_int(const char *key, int v)
{
    config_set_int(key, v);
    ui_rebuild("set:date");
}

static const char *date_name(int i)
{
    return i == 0 ? SYS("msg_datetime_fmt_mdy", "MM/DD/YYYY")
         : i == 1 ? SYS("msg_datetime_fmt_dmy", "DD/MM/YYYY") : SYS("msg_datetime_fmt_ymd", "YYYY/MM/DD");
}

static void act_date(Item *it)
{
    int cur = CLAMP(config_int("date_format", 0), 0, 2);
    panel_begin(it->title);
    for (int i = 0; i < 3; i++)
        panel_add(date_name(i), i == cur, set_int, "date_format", i);
    panel_show();
}

static void act_clock(Item *it)
{
    panel_begin(it->title);
    panel_add(SYS("msg_time_fmt_12", "12-Hour Clock"), !status_24h(), set_int, "clock_24h", 0);
    panel_add(SYS("msg_time_fmt_24", "24-Hour Clock"), status_24h(), set_int, "clock_24h", 1);
    panel_show();
}

void datetime_populate(Level *l)
{
    GDateTime *now = g_date_time_new_from_unix_local(app_walltime());
    char *day = status_format_date(now), *clock = status_format_clock(now);
    char *both = g_strdup_printf("%s %s", day, clock);
    set_row(l, "now", "Date and Time", "Displays the current date and time.", both, NULL);
    set_row(l, "zone", SYS("msg_timezone", "Time Zone"), "Displays the time zone of this system.",
            g_time_zone_get_identifier(g_date_time_get_timezone(now)), NULL);
    set_row(l, "date", SYS("msg_date_fmt", "Date Format"),
            SYS("msg_date_fmt_explanation", "Sets the order of display for year, month and day."),
            date_name(CLAMP(config_int("date_format", 0), 0, 2)), act_date);
    set_row(l, "clock", SYS("msg_time_fmt", "Time Format"),
            SYS("msg_time_fmt_explanation", "Sets the time display to either a 12-hour or 24-hour clock."),
            status_24h() ? SYS("msg_time_fmt_24", "24-Hour Clock") : SYS("msg_time_fmt_12", "12-Hour Clock"),
            act_clock);
    g_free(both);
    g_free(day);
    g_free(clock);
    g_date_time_unref(now);
}
