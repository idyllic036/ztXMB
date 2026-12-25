#include "gamescan.h"
#include "boot.h"
#include "drives.h"
#include "games.h"
#include "notify.h"
#include "pages.h"
#include "stream.h"
#include "ui_state.h"
#include "util.h"
#include <string.h>

#define TOOL "zrn-games"
#define MOST 5000

typedef struct { char *path, *name, *system, *why; bool sure, added, fresh; } Found;

typedef struct {
    char *path, *name;   /* of the drive */
    bool asked;          /* by the user, who sees the progress */
    Stream *stream;
    GPtrArray *found;
    char *error;
} Scan;

static GQueue waiting = G_QUEUE_INIT;  /* drives not yet searched */
static Scan *behind, *shown;           /* running: in the background, on the screen */
static GQueue ready = G_QUEUE_INIT;    /* found something; waiting for the end of the start-up */

bool gamescan_available(void) { return have_program(TOOL); }
bool gamescan_busy(void) { return behind || shown; }

static void found_free(void *p)
{
    Found *f = p;
    g_free(f->path);
    g_free(f->name);
    g_free(f->system);
    g_free(f->why);
    g_free(f);
}

static void scan_free(Scan *s)
{
    if (!s)
        return;
    stream_drop(s->stream);
    g_ptr_array_free(s->found, TRUE);
    g_free(s->path);
    g_free(s->name);
    g_free(s->error);
    g_free(s);
}

static Scan *scan_new(const char *path, const char *name)
{
    Scan *s = g_new0(Scan, 1);
    s->path = g_strdup(path);
    s->name = g_strdup(name);
    s->found = g_ptr_array_new_with_free_func(found_free);
    return s;
}

/* ---- choosing --------------------------------------------------------- */

static char *chosen_answer;

static void choose_line(const char *line, void *unused)
{
    (void)unused;
    g_free(chosen_answer);
    chosen_answer = g_utf8_make_valid(line, -1);
}

static void choose_done(bool ok, void *unused)
{
    (void)unused;
    const char *out = chosen_answer ? chosen_answer : "";
    if (dialog_is_busy())
        dialog_close();
    if (!proc_said_ok(ok, out))
        dialog_message(NULL, proc_error(out, "The operation could not be performed."));
    g_clear_pointer(&chosen_answer, g_free);
    games_refresh();
}

static void choose(const GPtrArray *rows, const char *path)
{
    (void)path;
    GString *in = g_string_new(NULL);
    for (unsigned i = 0; i < rows->len; i++) {
        const SelectRow *r = rows->pdata[i];
        g_string_append(in, "{\"path\": ");
        json_quote(in, r->arg);
        g_string_append(in, ", \"name\": ");
        json_quote(in, r->name);
        g_string_append(in, r->on ? ", \"add\": true}\n" : ", \"add\": false}\n");
    }
    if (proc_pretend(ARGV(TOOL, "choose"))) {
        g_printerr("%s", in->str);
    } else {
        g_clear_pointer(&chosen_answer, g_free);
        dialog_busy(tr("explore_plugin_full/msg_wait", "Please wait..."));
        if (!stream_start(ARGV(TOOL, "choose"), STREAM_PLAIN, in->str, choose_line, choose_done, NULL))
            choose_done(false, NULL);
    }
    g_string_free(in, TRUE);
}

/* New ones first, then by name. */
static int by_name(const void *a, const void *b)
{
    const Found *x = *(Found *const *)a, *y = *(Found *const *)b;
    return x->fresh != y->fresh ? y->fresh - x->fresh : g_utf8_collate(x->name, y->name);
}

static void offer(Scan *s, bool unasked)
{
    g_ptr_array_sort(s->found, by_name);
    select_begin("Select the games to add.", false, choose, s->path);
    for (unsigned i = 0; i < s->found->len; i++) {
        const Found *f = s->found->pdata[i];
        /* What was offered before and not taken is not ticked again. */
        select_add(f->name, games_system_name(f->system), f->sure ? NULL : f->why, f->path,
                   f->added || (f->sure && f->fresh));
    }
    select_show(NULL, unasked);
}

/* ---- searching -------------------------------------------------------- */

static void status(const Scan *s, int folders, int found)
{
    if (!s->asked)
        return;
    char *t = g_strdup_printf("%d %s searched, %d %s found", folders, folders == 1 ? "folder" : "folders", found,
                              found == 1 ? "game" : "games");
    progress_update(-1, t);
    g_free(t);
}

static void scan_line(const char *line, void *user)
{
    Scan *s = user;
    char *text = g_utf8_make_valid(line, -1);
    Json *j = json_parse(text);
    g_free(text);
    const char *event = json_str(j, "event", "");
    if (!strcmp(event, "progress")) {
        status(s, json_num(j, "folders", 0), json_num(j, "found", 0));
    } else if (!strcmp(event, "game")) {
        const char *path = json_str(j, "path", "");
        if (g_path_is_absolute(path) && s->found->len < MOST) {
            Found *f = g_new0(Found, 1);
            *f = (Found){g_strdup(path), g_strdup(json_str(j, "name", path)), g_strdup(json_str(j, "system", "")),
                         g_strdup(json_str(j, "why", NULL)), json_true(j, "sure"), json_true(j, "added"),
                         json_true(j, "new")};
            g_ptr_array_add(s->found, f);
        }
    } else if (json_get(j, "why")) {
        g_free(s->error);
        s->error = g_strdup(json_str(j, "why", ""));
    }
    json_free(j);
}

static void next(void);

static gboolean tell(void *unused)
{
    static unsigned timer;
    if (unused)
        timer = 0;
    /* Nothing disturbs the start-up sequence. */
    while (!boot_locked() && !g_queue_is_empty(&ready)) {
        Scan *s = g_queue_pop_head(&ready);
        int n = 0;
        for (unsigned i = 0; i < s->found->len; i++)
            n += ((Found *)s->found->pdata[i])->fresh;
        char *drive = drives_title(s->name);
        char *text = n == 1 ? g_strdup_printf("A new game was found on %s.", drive)
                            : g_strdup_printf("%d new games were found on %s.", n, drive);
        notify("info", text);
        g_free(text);
        g_free(drive);
        if (ui_idle())
            offer(s, true);
        scan_free(s);
    }
    if (!g_queue_is_empty(&ready) && !timer)
        timer = g_timeout_add(300, tell, &timer);
    return G_SOURCE_REMOVE;
}

static void behind_done(bool ok, void *user)
{
    Scan *s = user;
    s->stream = NULL;
    behind = NULL;
    bool fresh = false;
    for (unsigned i = 0; i < s->found->len; i++)
        fresh |= ((Found *)s->found->pdata[i])->fresh;
    if (!ok)
        g_printerr("%s scan: %s\n", TOOL, s->error ? s->error : "failed");
    if (ok && fresh) {
        g_queue_push_tail(&ready, s);
        tell(NULL);
    } else {
        scan_free(s);
    }
    next();
}

static void next(void)
{
    while (!behind && (behind = g_queue_pop_head(&waiting))) {
        behind->stream = stream_start(ARGV(TOOL, "scan", behind->path), STREAM_LOW, NULL, scan_line, behind_done,
                                      behind);
        if (!behind->stream)
            g_clear_pointer(&behind, scan_free);
    }
}

static void shown_done(bool ok, void *user)
{
    Scan *s = user;
    s->stream = NULL;
    shown = NULL;
    page_close();
    if (!ok)
        dialog_message(NULL, s->error && *s->error ? s->error : "The operation could not be performed.");
    else if (!s->found->len)
        dialog_message(NULL, "No games were found.");
    else if (app.mode != MODE_HIDDEN) /* else a program has started meanwhile */
        offer(s, false);
    scan_free(s);
}

static void cancel(void)
{
    g_clear_pointer(&shown, scan_free);
    page_close();
}

/* Forgets what is not on the screen about this drive. */
static void forget(const char *path)
{
    GQueue *const lists[] = {&waiting, &ready};
    for (unsigned i = 0; i < G_N_ELEMENTS(lists); i++)
        for (GList *l = lists[i]->head, *after; l; l = after) {
            after = l->next;
            if (!strcmp(((Scan *)l->data)->path, path)) {
                scan_free(l->data);
                g_queue_delete_link(lists[i], l);
            }
        }
    if (behind && !strcmp(behind->path, path))
        g_clear_pointer(&behind, scan_free);
}

void gamescan_new(const char *path, const char *name)
{
    if (!gamescan_available())
        return;
    g_queue_push_tail(&waiting, scan_new(path, name));
    next();
}

void gamescan_ask(const char *path, const char *name)
{
    forget(path);
    g_clear_pointer(&shown, scan_free);
    shown = scan_new(path, name);
    shown->asked = true;
    progress_show("Searching for games...\nPlease wait.", cancel);
    status(shown, 0, 0);
    shown->stream = stream_start(ARGV(TOOL, "scan", path), STREAM_PLAIN, NULL, scan_line, shown_done, shown);
    if (!shown->stream)
        shown_done(false, shown);
    next();
}

void gamescan_gone(const char *path)
{
    forget(path);
    if (shown && !strcmp(shown->path, path))
        cancel();
    if (select_is(choose, path))
        page_close();
    next();
}
