/* Display Settings: backlight and overscan. */
#include "settings.h"
#include "util.h"
#include <math.h>
#include <stdlib.h>

static char *light;         /* name below /sys/class/backlight */
static int want = -1;
static bool sending;

static int read_int(const char *file)
{
    char *p = g_build_filename("/sys/class/backlight", light, file, NULL), *v = read_file_line(p);
    int n = v ? atoi(v) : -1;
    g_free(p);
    g_free(v);
    return n;
}

static int percent(void)
{
    static bool looked;
    if (!looked) {
        looked = true;
        GDir *d = g_dir_open("/sys/class/backlight", 0, NULL);
        light = d ? g_strdup(g_dir_read_name(d)) : NULL;
        if (d)
            g_dir_close(d);
    }
    if (!light || !have_program("brightnessctl"))
        return -1;
    int max = read_int("max_brightness"), cur = read_int("brightness");
    return max > 0 && cur >= 0 ? (int)lround(cur * 100.0 / max) : -1;
}

static void send(void);

static void sent(bool ok, const char *out, void *u)
{
    (void)ok, (void)out, (void)u;
    sending = false;
    if (want >= 0)
        send();
    else
        ui_rebuild("set:display");
}

static void send(void)
{
    char v[16];
    g_snprintf(v, sizeof v, "%d%%", want);
    want = -1;
    sending = true;
    proc_change(ARGV("brightnessctl", "-q", "-c", "backlight", "-d", light, "set", v), 4000, sent, NULL);
}

static void set_light(const char *arg, int v)
{
    (void)arg;
    want = v;
    if (!sending)
        send();
}

/* Never below 5 %: a black panel could not be put right again. */
static void act_light(Item *it) { panel_slider(it->title, "display", MAX(5, percent()), 5, 5, set_light); }

static void set_overscan(const char *arg, int v)
{
    (void)arg;
    config_set_int("overscan", v);
    ui_rebuild("set:display");
}

static void act_overscan(Item *it)
{
    int cur = config_int("overscan", 0);
    panel_begin(it->title);
    for (int i = 0; i <= 5; i++) {
        char t[16];
        g_snprintf(t, sizeof t, "%d%%", i);
        panel_add(i ? t : SYS("msg_off", "Off"), i == cur, set_overscan, NULL, i);
    }
    panel_show();
}

void display_populate(Level *l)
{
    char v[16];
    int p = percent();
    if (p >= 0) {
        g_snprintf(v, sizeof v, "%d%%", p);
        set_row(l, "light", SYS("msg_brightness", "Brightness"), "Adjusts the brightness of the screen.",
                v, act_light);
    }
    int o = config_int("overscan", 0);
    g_snprintf(v, sizeof v, "%d%%", o);
    set_row(l, "overscan", "Display Area", "Set this option if the edges of the screen are cut off by the TV.",
            o ? v : SYS("msg_off", "Off"), act_overscan);
}
