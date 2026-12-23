/* Power Save Settings, on top of zrn-power. */
#include "settings.h"
#include "util.h"
#include "notify.h"
#include <string.h>

#define TOOL "zrn-power"

static struct {
    Json *st;           /* last good answer */
    int level;          /* -1 before the first answer */
    bool busy;
} P = {.level = -1};

bool power_available(void) { return P.st != NULL; }

static void got(bool ok, const char *out, void *u)
{
    (void)u;
    P.busy = false;
    Json *j = ok ? json_parse(out) : NULL;
    bool had = P.st != NULL;
    if (!j || j->type != J_OBJ || !json_get(j, "mode")) { /* no tool or no service */
        json_free(j);
        g_clear_pointer(&P.st, json_free);
        P.level = -1;
    } else {
        json_free(P.st);
        P.st = j;
        int level = (int)json_num(j, "level", 0);
        if (P.level >= 0 && level > P.level && !strcmp(json_str(j, "mode", ""), "auto"))
            notify("caution", "The charger was interrupted.\nCPU and GPU speed has been reduced.");
        P.level = level;
    }
    if (had != (P.st != NULL))
        ui_rebuild("cat:settings");
    ui_rebuild("set:power");
}

void power_refresh(void)
{
    if (P.busy || !have_program(TOOL))
        return;
    P.busy = true;
    proc_run(ARGV(TOOL, "status"), 6000, got, NULL);
}

void power_tick(void)
{
    static int n;
    n++;
    bool open = app.mode != MODE_HIDDEN && ui_level_open("set:power");
    if ((open && n % 2 == 0) || (app.running && n % 5 == 0))
        power_refresh();
}

/* ---- actions ---- */

static void changed(bool ok, const char *out, void *u)
{
    (void)u;
    if (!ok)
        dialog_message(NULL, proc_error(out, "The setting could not be changed."));
    P.busy = false;
    power_refresh();
}

static void set_mode(const char *mode, int n)
{
    (void)n;
    proc_change(ARGV(TOOL, "mode", mode), 8000, changed, NULL);
}

static const char *mode_name(const char *m)
{
    return !strcmp(m, "auto") ? SYS("msg_auto", "Automatic") : !strcmp(m, "manual") ? "Manual"
                                                                                    : SYS("msg_off", "Off");
}

static void act_mode(Item *it)
{
    static const char *const modes[] = {"auto", "manual", "off"};
    const char *cur = json_str(P.st, "mode", "");
    panel_begin(it->title);
    for (int i = 0; i < 3; i++)
        panel_add(mode_name(modes[i]), !strcmp(cur, modes[i]), set_mode, modes[i], 0);
    panel_show();
}

static void set_limit(const char *unit, int mhz)
{
    char v[16];
    g_snprintf(v, sizeof v, "%d", mhz);
    proc_change(ARGV(TOOL, "set", unit, mhz ? v : "max"), 8000, changed, NULL);
}

static char *mhz_text(int mhz, bool cpu)
{
    return cpu ? g_strdup_printf("%.1f GHz", mhz / 1000.0) : g_strdup_printf("%d MHz", mhz);
}

static void act_limit(Item *it)
{
    const Json *u = json_get(P.st, it->arg);
    int min = json_num(u, "min", 0), max = json_num(u, "max", 0), cur = json_num(u, "manual", 0);
    if (max <= 0)
        return;
    panel_begin(it->title);
    panel_add("Maximum", cur == 0, set_limit, it->arg, 0);
    int top = max % 100 ? max - max % 100 : max - 100;
    for (int v = top; v >= min && v > 0; v -= 100) {
        char *t = mhz_text(v, !strcmp(it->arg, "cpu"));
        panel_add(t, cur > v - 50 && cur <= v + 50, set_limit, it->arg, v);
        g_free(t);
    }
    panel_show();
}

static char *limit_text(const char *unit)
{
    const Json *u = json_get(P.st, unit);
    int lim = json_num(u, "limit", 0), max = json_num(u, "max", 0);
    return !lim || lim >= max ? g_strdup("Maximum") : mhz_text(lim, !strcmp(unit, "cpu"));
}

static void line(const char *k, char *v)
{
    dialog_line(k, v);
    g_free(v);
}

static const char *charger_text(void)
{
    const Json *c = json_get(P.st, "charger");
    return !c || c->type != J_BOOL ? "Unknown" : c->num ? "Connected" : SYS("msg_disconnect", "Not Connected");
}

static void act_status(Item *it)
{
    int levels = json_num(P.st, "levels", 0);
    dialog_info(it->title, NULL);
    dialog_line("Charger", charger_text());
    dialog_line("Charger Protection", mode_name(json_str(P.st, "mode", "")));
    const Json *d = json_get(P.st, "drops");
    int drops = d && d->kids ? (int)d->kids->len : (int)json_num(P.st, "drops", 0);
    line("Recent Interruptions", g_strdup_printf("%d", drops));
    line("CPU Speed Limit", limit_text("cpu"));
    const Json *g = json_get(P.st, "gpu");
    if (g && g->type == J_OBJ)
        line("GPU Speed Limit", limit_text("gpu"));
    line("Current Step", g_strdup_printf("%d / %d", MAX(P.level, 0), levels));
    int learned = json_num(P.st, "learned", 0);
    line("Learned Limit", learned ? g_strdup_printf("Step %d", learned) : g_strdup("None"));
}

static void do_forget(const char *a, int n)
{
    (void)a, (void)n;
    proc_change(ARGV(TOOL, "forget"), 8000, changed, NULL);
}

static void act_forget(Item *it)
{
    dialog_confirm(it->title, "The learned limit will be deleted.\nAre you sure you want to continue?", NULL,
                   do_forget, NULL, 0);
}

void power_populate(Level *l)
{
    if (!P.st)
        return;
    set_row(l, "mode", "Charger Protection", "Lowers the CPU and GPU speed when the charger cannot deliver "
            "enough power.", mode_name(json_str(P.st, "mode", "")), act_mode);
    char *v = limit_text("cpu");
    set_row(l, "cpu", "CPU Speed Limit", "Sets the highest speed of the CPU. Charger Protection changes to "
            "[Manual].", v, act_limit)->arg = g_strdup("cpu");
    g_free(v);
    const Json *g = json_get(P.st, "gpu");
    if (g && g->type == J_OBJ) {
        v = limit_text("gpu");
        set_row(l, "gpu", "GPU Speed Limit", "Sets the highest speed of the GPU. Charger Protection changes to "
                "[Manual].", v, act_limit)->arg = g_strdup("gpu");
        g_free(v);
    }
    set_row(l, "status", "Charger Status", "Displays the state of the charger and the current limits.",
            charger_text(), act_status);
    set_row(l, "forget", "Forget Learned Limit", "Deletes the speed limit that was found automatically.", NULL,
            act_forget);
}
