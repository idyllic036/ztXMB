#include "store.h"
#include "games.h"
#include "notify.h"
#include "pages.h"
#include "stream.h"
#include "util.h"
#include <string.h>

#define TOOL "zrn-store"
#define PICKS 5
#define S(o, k) json_str(o, k, "")
#define TITLES "explore_plugin_full/msg_no_title"

static GPtrArray *offers;   /* Json*, one per game */
static GPtrArray *mixed;    /* the same in random order, not owned */
static unsigned first;      /* of the random ones shown */
static char *trouble;       /* why there is no list */
static bool loading;

static struct {
    Stream *stream;
    char *id, *name, *why, *game;
    bool ok, cancelled;
} job;

static const Json *offer(const char *id)
{
    for (unsigned i = 0; offers && i < offers->len; i++)
        if (!strcmp(S(offers->pdata[i], "id"), id))
            return offers->pdata[i];
    return NULL;
}

/* ---- the list --------------------------------------------------------- */

static void free_json(void *j) { json_free(j); }

static void mix(void)
{
    if (mixed)
        g_ptr_array_free(mixed, TRUE);
    mixed = g_ptr_array_new();
    first = 0;
    for (unsigned i = 0; offers && i < offers->len; i++)
        g_ptr_array_add(mixed, offers->pdata[i]);
    for (unsigned i = mixed->len; i > 1; i--) {
        unsigned k = g_random_int_range(0, i);
        void *t = mixed->pdata[i - 1];
        mixed->pdata[i - 1] = mixed->pdata[k];
        mixed->pdata[k] = t;
    }
}

static void loaded(bool ok, const char *out, void *unused)
{
    (void)unused;
    loading = false;
    g_clear_pointer(&trouble, g_free);
    GPtrArray *now = g_ptr_array_new_with_free_func(free_json);
    char **lines = g_strsplit(out, "\n", -1);
    for (char **l = lines; ok && *l; l++) {
        Json *j = **l ? json_parse(*l) : NULL;
        if (j && *S(j, "id") && *S(j, "name"))
            g_ptr_array_add(now, j);
        else
            json_free(j);
    }
    g_strfreev(lines);
    if (!ok)
        trouble = g_strdup(proc_error(out, "The list of the Store could not be read."));
    /* After an installation the random ones stay where they are. */
    bool same = offers && mixed && offers->len == now->len;
    for (unsigned i = 0; same && i < now->len; i++)
        same = !strcmp(S(offers->pdata[i], "id"), S(now->pdata[i], "id"));
    GPtrArray *old = offers;
    offers = now;
    if (same) {
        for (unsigned i = 0; i < mixed->len; i++)
            mixed->pdata[i] = (void *)offer(S(mixed->pdata[i], "id"));
    } else {
        mix();
    }
    if (old)
        g_ptr_array_free(old, TRUE);
    ui_rebuild("store");
}

static void load(void)
{
    if (loading)
        return;
    loading = true;
    proc_run(ARGV(TOOL, "list"), 40000, loaded, NULL);
}

/* ---- installing ------------------------------------------------------- */

static void start_game(const char *id, int n)
{
    (void)n;
    games_start(id);
}

static void job_line(const char *line, void *unused)
{
    (void)unused;
    char *text = g_utf8_make_valid(line, -1);
    Json *j = json_parse(text);
    g_free(text);
    if (!strcmp(S(j, "event"), "progress")) {
        double total = json_num(j, "total", 0), done = json_num(j, "done", 0);
        const char *name = S(j, "name");
        bool unpacking = g_str_has_prefix(name, "Installing ");
        if (!job.cancelled) {
            char *a = g_format_size(done), *b = g_format_size(total);
            char *status = unpacking ? g_strdup(name) : g_strdup_printf("%s   %s / %s", name, a, b);
            progress_update(total > 0 ? done / total : -1, status);
            g_free(status);
            g_free(a);
            g_free(b);
        }
    } else if (json_get(j, "ok")) {
        job.ok = json_true(j, "ok");
        g_free(job.why);
        g_free(job.game);
        job.why = g_strdup(S(j, "why"));
        job.game = g_strdup(S(j, "game"));
    }
    json_free(j);
}

static void job_done(bool ok, void *unused)
{
    (void)unused;
    job.stream = NULL;
    page_close();
    dialog_close(); /* perhaps the question whether to cancel */
    ok = ok && job.ok && job.game && *job.game;
    games_refresh();
    load();
    if (app.mode == MODE_HIDDEN) {
        char *t = g_strdup_printf("%s\n%s", job.name, ok ? "Install completed." : job.why ? job.why : "");
        notify(ok ? "info" : "caution", g_strchomp(t));
        g_free(t);
    } else if (ok) {
        dialog_confirm(job.name, "Install completed.\nDo you want to start the game now?", NULL, start_game, job.game, 0);
    } else if (!job.cancelled) {
        dialog_message(job.name, job.why && *job.why ? job.why : "An error occurred during the install operation.");
    }
}

static void do_cancel(const char *arg, int n)
{
    (void)arg, (void)n;
    if (!job.stream)
        return;
    job.cancelled = true;
    progress_show(tr("sysconf_plugin/msg_canceling", "Canceling...\nPlease wait."), NULL);
    stream_term(job.stream);
}

static void ask_cancel(void)
{
    dialog_confirm(NULL, tr("explore_plugin_full/msg_download_cancel_ask", "Do you want to cancel the download operation?"),
                   NULL, do_cancel, NULL, 0);
}

static void install(const char *id, int n)
{
    (void)n;
    const Json *g = offer(id);
    if (!g || job.stream || proc_pretend(ARGV(TOOL, "install", id)))
        return;
    g_free(job.id);
    g_free(job.name);
    g_clear_pointer(&job.why, g_free);
    g_clear_pointer(&job.game, g_free);
    job.id = g_strdup(id);
    job.name = g_strdup(S(g, "name"));
    job.ok = job.cancelled = false;
    progress_show("Downloading...\nPlease wait.", ask_cancel);
    job.stream = stream_start(ARGV(TOOL, "install", job.id), STREAM_PLAIN, NULL, job_line, job_done, NULL);
    if (!job.stream)
        job_done(false, NULL);
}

static void act_offer(Item *it)
{
    const Json *g = offer(it->arg);
    if (!g)
        return;
    if (*S(g, "game")) {
        games_start(S(g, "game"));
        return;
    }
    char *size = g_format_size(json_num(g, "size", 0));
    char *body = g_strdup_printf("%s\n\nDo you want to download and install this game? (%s)", S(g, "about"), size);
    dialog_confirm(S(g, "name"), body, NULL, install, it->arg, 0);
    g_free(body);
    g_free(size);
}

static void info(const char *id, int n)
{
    (void)n;
    const Json *g = offer(id);
    if (!g)
        return;
    char *size = g_format_size(json_num(g, "size", 0));
    dialog_info(S(g, "name"), NULL);
    dialog_line("Format", games_system_name(S(g, "system")));
    dialog_line("Version", S(g, "version"));
    dialog_line("Created By", S(g, "author"));
    dialog_line("License", S(g, "licence"));
    dialog_line("Size", size);
    dialog_line("Source", S(g, "source"));
    g_free(size);
}

static void offer_options(Item *it)
{
    const Json *g = offer(it->arg);
    if (!g)
        return;
    panel_begin(it->title);
    if (*S(g, "game"))
        panel_add("Start", false, start_game, S(g, "game"), 0);
    else
        panel_add("Download", false, install, it->arg, 0);
    panel_add("Information", false, info, it->arg, 0);
    panel_show();
}

/* ---- columns ---------------------------------------------------------- */

static void add_offer(Level *l, const Json *g)
{
    char *size = g_format_size(json_num(g, "size", 0));
    char *sub = g_strdup_printf("%s   %s", games_system_name(S(g, "system")), *S(g, "game") ? "Installed" : size);
    Item *it = ui_item(l, S(g, "id"), S(g, "name"), sub);
    g_free(sub);
    g_free(size);
    it->arg = g_strdup(S(g, "id"));
    it->activate = act_offer;
    it->options = offer_options;
    item_icon(it, IMG_BUILTIN, "windows-game", NULL);
}

/* True when there is nothing else to show. */
static bool no_list(Level *l)
{
    if (offers && offers->len)
        return false;
    ui_note(l, loading ? tr("explore_plugin_full/msg_wait", "Please wait...")
               : trouble ? trouble : tr(TITLES, "There are no titles."));
    return true;
}

static void populate_system(Level *l)
{
    if (no_list(l))
        return;
    for (unsigned i = 0; i < offers->len; i++)
        if (!strcmp(S(offers->pdata[i], "system"), l->arg))
            add_offer(l, offers->pdata[i]);
    if (!l->items->len)
        ui_note(l, tr(TITLES, "There are no titles."));
}

static void populate_found(Level *l)
{
    if (no_list(l))
        return;
    char *want = g_utf8_casefold(l->arg, -1);
    for (unsigned i = 0; i < offers->len; i++) {
        const Json *g = offers->pdata[i];
        char *all = g_strjoin("\n", S(g, "name"), S(g, "author"), S(g, "about"), NULL);
        char *have = g_utf8_casefold(all, -1);
        if (strstr(have, want))
            add_offer(l, g);
        g_free(have);
        g_free(all);
    }
    g_free(want);
    if (!l->items->len)
        ui_note(l, tr(TITLES, "There are no titles."));
}

static void act_others(Item *it)
{
    (void)it;
    first += PICKS;
    if (!mixed || first >= mixed->len)
        mix();
    ui_rebuild("store:random");
}

static void populate_random(Level *l)
{
    if (no_list(l))
        return;
    for (unsigned i = first; i < mixed->len && i < first + PICKS; i++)
        add_offer(l, mixed->pdata[i]);
    if (mixed->len > PICKS) {
        Item *it = ui_item(l, "others", "Show Others", NULL);
        it->activate = act_others;
        item_icon(it, IMG_BUILTIN, "store", NULL);
    }
}

static void find_text(const char *text, const char *arg)
{
    (void)arg;
    char *t = g_strstrip(g_strdup(text));
    if (*t) {
        char *key = g_strconcat("store:find:", t, NULL);
        ui_push(key, t, populate_found, t);
        g_free(key);
    }
    g_free(t);
}

static void act_search(Item *it) { text_show(it->title, "", find_text, NULL); }

static void act_random(Item *it)
{
    mix();
    ui_push("store:random", it->title, populate_random, NULL);
}

static void act_system(Item *it)
{
    char *key = g_strconcat("store:system:", it->arg, NULL);
    ui_push(key, it->title, populate_system, it->arg);
    g_free(key);
}

static void populate_store(Level *l)
{
    if (no_list(l))
        return;
    Item *it = ui_item(l, "search", "Search", NULL);
    it->activate = act_search;
    item_icon(it, IMG_BUILTIN, "search", NULL);
    it = ui_item(l, "random", "Random", NULL);
    it->activate = act_random;
    it->submenu = true;
    item_icon(it, IMG_BUILTIN, "store", NULL);
    static const char *const order[] = {"windows", "ps3", "ps2", "ps1", "gc", "wii"};
    for (unsigned s = 0; s < G_N_ELEMENTS(order); s++) {
        int n = 0;
        for (unsigned i = 0; i < offers->len; i++)
            n += !strcmp(S(offers->pdata[i], "system"), order[s]);
        if (!n)
            continue;
        char *sub = g_strdup_printf(n == 1 ? "%d title" : "%d titles", n);
        it = ui_item(l, order[s], games_system_name(order[s]), sub);
        g_free(sub);
        it->arg = g_strdup(order[s]);
        it->activate = act_system;
        it->submenu = true;
        item_icon(it, IMG_BUILTIN, "game-folder", NULL);
    }
}

static void act_store(Item *it)
{
    load();
    ui_push("store", it->title, populate_store, NULL);
}

void store_add_entry(Level *l)
{
    if (!have_program(TOOL))
        return;
    Item *it = ui_item(l, "store", "Store", NULL);
    it->submenu = true;
    it->activate = act_store;
    item_icon(it, IMG_BUILTIN, "store", NULL);
}
