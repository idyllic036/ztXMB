#include "drives.h"
#include "gamescan.h"
#include "games.h"
#include "notify.h"
#include "pages.h"
#include "stream.h"
#include "util.h"
#include <string.h>

#define TOOL "zrn-drives"
#define SEARCH_S 15 /* so long after the start, or after a drive came, a drive may still turn up */

typedef struct {
    char *id, *name, *path, *fs, *why; /* path: NULL while it is not mounted */
    double size, free;
    bool readonly, mounting;
    double since; /* when it was seen mounted first */
} Drive;

static GPtrArray *drives;
static int pause_s = 1;
static double started, first;

static double seconds(void) { return g_get_monotonic_time() / 1e6; }

static void drive_free(void *p)
{
    Drive *d = p;
    g_free(d->id);
    g_free(d->name);
    g_free(d->path);
    g_free(d->fs);
    g_free(d->why);
    g_free(d);
}

static Drive *find(const GPtrArray *list, const char *id)
{
    for (unsigned i = 0; list && i < list->len; i++)
        if (!strcmp(((Drive *)list->pdata[i])->id, id))
            return list->pdata[i];
    return NULL;
}

char *drives_title(const char *name)
{
    /* The name may hold anything, so it is not looked at for "%1" or "%s". */
    char **part = g_strsplit(tr("explore_plugin_full/msg_usb_id", "USB Device (%1)"), "%1", 2);
    char *s = g_strconcat(part[0], name, part[1], NULL);
    g_strfreev(part);
    return s;
}

bool drives_readonly(const char *path)
{
    for (unsigned i = 0; drives && i < drives->len; i++) {
        const Drive *d = drives->pdata[i];
        if (d->path && path_inside(path, d->path))
            return d->readonly;
    }
    return false;
}

DriveState drives_state(const char *id, const char *name, const char **why)
{
    double now = seconds();
    for (unsigned i = 0; drives && i < drives->len; i++) {
        const Drive *d = drives->pdata[i];
        if (*id ? strcmp(d->id, id) : strcmp(d->name, name))
            continue;
        if (d->mounting || (d->path && now - d->since < SEARCH_S)) /* the list of games follows */
            return DRIVE_SEARCHING;
        if (!d->path && d->why) {
            *why = d->why;
            return DRIVE_FAILED;
        }
    }
    return first > 0 && now - first < SEARCH_S ? DRIVE_SEARCHING : DRIVE_AWAY;
}

/* The time for searching is over: say so. */
static gboolean search_over(void *unused)
{
    (void)unused;
    games_changed();
    return G_SOURCE_REMOVE;
}

/* ---- what comes and goes ---------------------------------------------- */

static bool level_inside(const Level *l, const char *root)
{
    const char *p = media_level_path(l);
    return p && path_inside(p, root);
}

static bool has_path(const GPtrArray *list, const char *path)
{
    for (unsigned i = 0; i < list->len; i++)
        if (!g_strcmp0(((Drive *)list->pdata[i])->path, path))
            return true;
    return false;
}

static void take(GPtrArray *now)
{
    GPtrArray *before = drives;
    bool changed = false, left = false;
    for (unsigned i = 0; i < now->len; i++) {
        Drive *d = now->pdata[i];
        const Drive *was = find(before, d->id);
        d->since = was && was->path && d->path ? was->since : seconds();
    }
    drives = now;
    for (unsigned i = 0; before && i < before->len; i++) {
        const Drive *d = before->pdata[i];
        if (!d->path || has_path(now, d->path))
            continue;
        changed = true;
        left |= ui_leave(level_inside, d->path);
        gamescan_gone(d->path);
        media_forget(d->path);
    }
    ui_rebuild("cat:");
    ui_rebuild("files:");
    for (unsigned i = 0; i < now->len; i++) {
        const Drive *d = now->pdata[i];
        if (!d->path || (before && has_path(before, d->path)))
            continue;
        changed = true;
        g_timeout_add(SEARCH_S * 1000 + 200, search_over, NULL);
        gamescan_new(d->path, d->name);
    }
    if (before)
        g_ptr_array_free(before, TRUE);
    games_changed();
    if (changed)
        games_refresh(); /* games on a drive can be started only while it is there */
    if (left && !ui_dialog_open() && !page_open())
        dialog_message(NULL, tr("explore_plugin_full/msg_error_no_usb", "There is no USB device inserted."));
    if (app.wake)
        app.wake();
}

static void got_line(const char *line, void *unused)
{
    (void)unused;
    Json *j = json_parse(line);
    const Json *list = json_get(j, "drives");
    if (list && list->type == J_ARR && !strcmp(json_str(j, "event", ""), "drives")) {
        GPtrArray *now = g_ptr_array_new_with_free_func(drive_free);
        for (unsigned i = 0; i < list->kids->len; i++) {
            const Json *k = list->kids->pdata[i];
            const char *id = json_str(k, "id", ""), *path = json_str(k, "path", "");
            if (!*id || find(now, id))
                continue;
            Drive *d = g_new0(Drive, 1);
            *d = (Drive){.id = g_strdup(id), .name = g_strdup(json_str(k, "name", id)),
                         .path = *path == '/' && path[1] ? g_strdup(path) : NULL, .fs = g_strdup(json_str(k, "fs", "")),
                         .why = g_strdup(json_str(k, "why", NULL)), .size = json_num(k, "size", 0),
                         .free = json_num(k, "free", 0), .readonly = json_true(k, "readonly"),
                         .mounting = json_true(k, "mounting")};
            g_ptr_array_add(now, d);
        }
        take(now);
    }
    json_free(j);
}

/* ---- the watcher ------------------------------------------------------ */

static gboolean start(void *unused);

/* What is mounted stays so without it: the list is kept until it is back. */
static void ended(bool ok, void *unused)
{
    (void)ok, (void)unused;
    if (app.dry_run && !app.run_tools)
        return;
    if (g_get_monotonic_time() / 1e6 - started > 60)
        pause_s = 1;
    g_printerr("%s ended; again in %d s\n", TOOL, pause_s);
    g_timeout_add_seconds(pause_s, start, NULL);
    pause_s = MIN(pause_s * 2, 60);
}

static gboolean start(void *unused)
{
    (void)unused;
    started = g_get_monotonic_time() / 1e6;
    /* watch mounts drives, so a dry run only looks once. */
    bool look = app.dry_run && !app.run_tools;
    if (!stream_start(ARGV(TOOL, look ? "list" : "watch"), STREAM_HOLD, NULL, got_line, ended, NULL))
        ended(false, NULL);
    return G_SOURCE_REMOVE;
}

void drives_init(void)
{
    if (!have_program(TOOL))
        return;
    first = seconds();
    g_timeout_add(SEARCH_S * 1000 + 200, search_over, NULL);
    start(NULL);
}

/* ---- items ------------------------------------------------------------ */

static void no_drive(void)
{
    dialog_message(NULL, tr("explore_plugin_full/msg_error_no_usb", "There is no USB device inserted."));
}

/* mount and eject: the new list comes from the watcher. u: said when it worked. */
static void after(bool ok, const char *out, void *u)
{
    if (dialog_is_busy())
        dialog_close();
    if (!proc_said_ok(ok, out))
        dialog_message(NULL, proc_error(out, tr("explore_plugin_full/msg_error_usb_no_access",
                                                "The USB device cannot be accessed.")));
    else if (u)
        notify("info", u);
}

static void act_drive(Item *it)
{
    const Drive *d = find(drives, it->arg);
    if (!d) {
        no_drive();
    } else if (d->path) {
        media_push(it->num, d->path, it->title);
    } else if (!d->mounting) {
        dialog_busy(tr("explore_plugin_full/msg_wait", "Please wait..."));
        proc_change(ARGV(TOOL, "mount", d->id), 90000, after, NULL);
    }
}

static void search(const char *id, int n)
{
    (void)n;
    const Drive *d = find(drives, id);
    if (d && d->path)
        gamescan_ask(d->path, d->name);
    else
        no_drive();
}

static void eject(const char *id, int n)
{
    (void)n;
    const Drive *d = find(drives, id);
    if (!d) {
        no_drive();
        return;
    }
    if (d->path)
        gamescan_gone(d->path); /* it would keep the drive busy */
    dialog_busy(tr("explore_plugin_full/msg_wait", "Please wait..."));
    proc_change(ARGV(TOOL, "eject", id), 180000, after, "The USB device can now be removed.");
}

static void info(const char *id, int n)
{
    (void)n;
    const Drive *d = find(drives, id);
    if (!d) {
        no_drive();
        return;
    }
    char *title = drives_title(d->name), *size = format_size(d->size), *free = format_size(d->free);
    dialog_info(title, "usb");
    dialog_line(tr("explore_plugin_full/msg_format", "Format"), d->fs);
    dialog_line(tr("explore_plugin_full/msg_size", "Size"), d->size > 0 ? size : NULL);
    dialog_line(tr("explore_plugin_full/msg_space", "Free Space"), d->path ? free : NULL);
    dialog_line("Status", d->why);
    dialog_line("Location", d->path);
    g_free(title);
    g_free(size);
    g_free(free);
}

static void options(Item *it)
{
    const Drive *d = find(drives, it->arg);
    if (d && d->path && gamescan_available())
        panel_add("Search for Games", false, search, it->arg, 0);
    panel_add("Remove Device", false, eject, it->arg, 0);
    panel_add(tr("explore_plugin_full/msg_info", "Information"), false, info, it->arg, 0);
}

void drives_add_items(Level *l, MediaKind k)
{
    for (unsigned i = 0; drives && i < drives->len; i++) {
        const Drive *d = drives->pdata[i];
        if (k == MEDIA_FOLDERS && (!d->path || d->readonly)) /* nothing can be put there */
            continue;
        char *key = g_strconcat("drive:", d->id, NULL), *title = drives_title(d->name);
        Item *it = ui_item(l, key, title, d->mounting ? tr("explore_plugin_full/msg_wait", "Please wait...") : d->why);
        it->loading = d->mounting;
        g_free(key);
        g_free(title);
        it->arg = g_strdup(d->id);
        it->num = k;
        it->submenu = d->path != NULL;
        it->activate = act_drive;
        it->options = k == MEDIA_FOLDERS ? NULL : options;
        item_icon(it, IMG_BUILTIN, "usb", NULL);
    }
}
