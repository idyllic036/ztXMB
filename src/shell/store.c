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

/* One question to zrn-store and its answer; there is one for each open column. */
typedef struct {
    char *key, *system, *text;  /* of the column; what is asked for */
    GPtrArray *offers;          /* Json*, one per game */
    char *trouble;
    unsigned first;             /* of the random ones shown */
    bool loading;
} View;

static GHashTable *views;       /* key: View */
static GPtrArray *sources;      /* Json*; NULL before the first answer */
static char *sources_trouble;

static struct {
    Stream *stream;
    char *id, *name, *why, *game;
    bool ok, cancelled;
} job;

static const Json *offer(const char *id)
{
    GHashTableIter i;
    void *v;
    if (!views)
        return NULL;
    g_hash_table_iter_init(&i, views);
    while (g_hash_table_iter_next(&i, NULL, &v)) {
        const GPtrArray *offers = ((View *)v)->offers;
        for (unsigned k = 0; k < offers->len; k++)
            if (!strcmp(S(offers->pdata[k], "id"), id))
                return offers->pdata[k];
    }
    return NULL;
}

/* ---- the lists -------------------------------------------------------- */

static void free_json(void *j) { json_free(j); }

static void view_free(void *p)
{
    View *v = p;
    g_free(v->key);
    g_free(v->system);
    g_free(v->text);
    g_free(v->trouble);
    g_ptr_array_free(v->offers, TRUE);
    g_free(v);
}

/* Every line that has this field; trouble: what else was said. */
static GPtrArray *rows(const char *out, const char *field, char **trouble)
{
    GPtrArray *a = g_ptr_array_new_with_free_func(free_json);
    char **lines = g_strsplit(out, "\n", -1);
    for (char **l = lines; *l; l++) {
        Json *j = **l ? json_parse(*l) : NULL;
        if (j && *S(j, field) && *S(j, "name")) {
            g_ptr_array_add(a, j);
            continue;
        }
        if (j && *S(j, "trouble")) {
            g_free(*trouble);
            *trouble = g_strdup(S(j, "trouble"));
        }
        json_free(j);
    }
    g_strfreev(lines);
    return a;
}

static void loaded(bool ok, const char *out, void *user)
{
    char *key = user;
    View *v = g_hash_table_lookup(views, key);
    if (v) {
        v->loading = false;
        g_clear_pointer(&v->trouble, g_free);
        g_ptr_array_free(v->offers, TRUE);
        v->offers = rows(ok ? out : "", "id", &v->trouble);
        v->first = 0;
        if (!ok)
            v->trouble = g_strdup(proc_error(out, "The list of the Store could not be read."));
        ui_rebuild(key);
    }
    g_free(key);
}

static void load(View *v)
{
    if (v->loading)
        return;
    v->loading = true;
    if (!strcmp(v->key, "store:random"))
        proc_run(ARGV(TOOL, "random"), 90000, loaded, g_strdup(v->key));
    else if (v->system)
        proc_run(ARGV(TOOL, "find", "--system", v->system), 90000, loaded, g_strdup(v->key));
    else
        proc_run(ARGV(TOOL, "find", v->text), 90000, loaded, g_strdup(v->key));
}

static void populate_view(Level *l);

static void open_view(const char *key, const char *title, const char *system, const char *text)
{
    if (!views)
        views = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, view_free);
    View *v = g_hash_table_lookup(views, key);
    if (!v) {
        v = g_new0(View, 1);
        *v = (View){.key = g_strdup(key), .system = g_strdup(system), .text = g_strdup(text),
                    .offers = g_ptr_array_new_with_free_func(free_json)};
        g_hash_table_insert(views, v->key, v);
    } else if (!v->loading) {
        g_ptr_array_set_size(v->offers, 0); /* asked again each time it is opened */
    }
    load(v);
    ui_push(key, title, populate_view, NULL);
}

static void sources_loaded(bool ok, const char *out, void *unused)
{
    (void)unused;
    if (sources)
        g_ptr_array_free(sources, TRUE);
    g_clear_pointer(&sources_trouble, g_free);
    sources = rows(ok ? out : "", "url", &sources_trouble);
    if (!ok)
        sources_trouble = g_strdup(proc_error(out, "The sources could not be read."));
    ui_rebuild("store:sources");
}

static void load_sources(void) { proc_run(ARGV(TOOL, "sources"), 10000, sources_loaded, NULL); }

static void set_game(Json *g, const char *id)
{
    for (unsigned i = 0; i < g->kids->len; i++) {
        Json *k = g->kids->pdata[i];
        if (k->key && !strcmp(k->key, "game")) {
            g_free(k->str);
            k->str = g_strdup(id);
            k->type = J_STR;
        }
    }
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
        bool plain = g_str_has_prefix(name, "Installing ") || *S(j, "text"); /* a torrent says it itself */
        if (!job.cancelled) {
            char *a = g_format_size(done), *b = g_format_size(total);
            char *status = plain ? g_strdup(*S(j, "text") ? S(j, "text") : name) : g_strdup_printf("%s   %s / %s", name, a, b);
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
    if (ok && views) { /* it is there now */
        GHashTableIter i;
        void *v;
        g_hash_table_iter_init(&i, views);
        while (g_hash_table_iter_next(&i, NULL, &v))
            for (unsigned k = 0; k < ((View *)v)->offers->len; k++)
                if (!strcmp(S(((View *)v)->offers->pdata[k], "id"), job.id))
                    set_game(((View *)v)->offers->pdata[k], job.game);
        ui_rebuild("store:");
    }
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

static char *size_text(const Json *g)
{
    double n = json_num(g, "size", 0);
    return json_true(g, "torrent") ? g_strdup("Torrent") : n > 0 ? g_format_size(n) : g_strdup("Size unknown");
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
    char *size = size_text(g), *about = g_utf8_substring(S(g, "about"), 0, MIN(200, g_utf8_strlen(S(g, "about"), -1)));
    char *body = g_strdup_printf("%s%sDo you want to download and install this game? (%s)", about, *about ? "\n\n" : "", size);
    g_free(about);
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
    char *size = size_text(g);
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
    char *size = size_text(g);
    char *sub = g_strdup_printf("%s   %s   %s", games_system_name(S(g, "system")), *S(g, "game") ? "Installed" : size,
                                S(g, "source"));
    Item *it = ui_item(l, S(g, "id"), S(g, "name"), sub);
    g_free(sub);
    g_free(size);
    it->arg = g_strdup(S(g, "id"));
    it->activate = act_offer;
    it->options = offer_options;
    item_icon(it, IMG_BUILTIN, "windows-game", NULL);
}

static void act_others(Item *it)
{
    View *v = g_hash_table_lookup(views, it->arg);
    if (!v || v->loading)
        return;
    v->first += PICKS;
    if (v->first >= v->offers->len) {
        g_ptr_array_set_size(v->offers, 0);
        load(v);
    }
    ui_rebuild(it->arg);
}

static void populate_view(Level *l)
{
    const View *v = g_hash_table_lookup(views, l->key);
    if (!v)
        return;
    bool some = !strcmp(l->key, "store:random");
    unsigned end = some ? MIN(v->offers->len, v->first + PICKS) : v->offers->len;
    for (unsigned i = some ? v->first : 0; i < end; i++)
        add_offer(l, v->offers->pdata[i]);
    if (some && l->items->len) {
        Item *it = ui_item(l, "others", "Show Others", NULL);
        it->arg = g_strdup(l->key);
        it->activate = act_others;
        item_icon(it, IMG_BUILTIN, "store", NULL);
    }
    if (!l->items->len)
        ui_note(l, v->loading ? tr("explore_plugin_full/msg_wait", "Please wait...")
                   : v->trouble ? v->trouble : tr(TITLES, "There are no titles."));
    else if (v->trouble)
        ui_note(l, v->trouble); /* a source did not answer */
}

static void find_text(const char *text, const char *arg)
{
    (void)arg;
    char *t = g_strstrip(g_strdup(text));
    if (*t) {
        char *key = g_strconcat("store:find:", t, NULL);
        open_view(key, t, NULL, t);
        g_free(key);
    }
    g_free(t);
}

static void act_search(Item *it) { text_show(it->title, "", find_text, NULL); }
static void act_random(Item *it) { open_view("store:random", it->title, NULL, NULL); }

static void act_system(Item *it)
{
    char *key = g_strconcat("store:system:", it->arg, NULL);
    open_view(key, it->title, it->arg, NULL);
    g_free(key);
}

/* ---- sources ---- */

static void source_changed(bool ok, const char *out, void *unused)
{
    (void)unused;
    if (dialog_is_busy())
        dialog_close();
    Json *j = json_parse(out);
    if (!proc_said_ok(ok, out))
        dialog_message(NULL, proc_error(out, "The operation could not be performed."));
    else if (*S(j, "note"))
        dialog_message(NULL, S(j, "note"));
    json_free(j);
    load_sources();
}

static void add_source(const char *address, const char *arg)
{
    (void)arg;
    dialog_busy(tr("explore_plugin_full/msg_wait", "Please wait..."));
    proc_change(ARGV(TOOL, "source-add", address), 60000, source_changed, NULL);
}

static void remove_source(const char *url, int n)
{
    (void)n;
    proc_change(ARGV(TOOL, "source-remove", url), 10000, source_changed, NULL);
}

static void ask_remove_source(const char *url, int n)
{
    (void)n;
    dialog_confirm(NULL, "The source will be removed from the Store. Installed games are kept.\n"
                         "Are you sure you want to continue?", NULL, remove_source, url, 0);
}

static char *old_source;

static void change_source(const char *address, const char *arg)
{
    (void)arg;
    dialog_busy(tr("explore_plugin_full/msg_wait", "Please wait..."));
    proc_change(ARGV(TOOL, "source-change", old_source, address), 60000, source_changed, NULL);
}

static void edit_source(const char *url, int n)
{
    (void)n;
    g_free(old_source);
    old_source = g_strdup(url);
    address_show("Edit Address", old_source, change_source, NULL);
}

static void source_options(Item *it)
{
    panel_begin(it->title);
    if (strcmp(it->arg, "https://archive.org"))
        panel_add("Edit Address", false, edit_source, it->arg, 0);
    panel_add("Remove", false, ask_remove_source, it->arg, 0);
    panel_show();
}

static void act_add_source(Item *it) { address_show(it->title, "https://", add_source, NULL); }

static void populate_sources(Level *l)
{
    Item *it = ui_item(l, "add", "Add Source", "Enter the address of a server or of a list (.json).");
    it->activate = act_add_source;
    item_icon(it, IMG_BUILTIN, "add", NULL);
    for (unsigned i = 0; sources && i < sources->len; i++) {
        const Json *s = sources->pdata[i];
        it = ui_item(l, S(s, "url"), S(s, "name"), json_true(s, "own") ? "Checked list of the Store" : S(s, "url"));
        it->arg = g_strdup(S(s, "url"));
        it->activate = source_options;
        it->options = source_options;
        item_icon(it, IMG_BUILTIN, "browser", NULL);
    }
    if (sources_trouble)
        ui_note(l, sources_trouble);
}

static void act_sources(Item *it)
{
    load_sources();
    ui_push("store:sources", it->title, populate_sources, NULL);
}

static void populate_store(Level *l)
{
    Item *it = ui_item(l, "search", "Search", NULL);
    it->activate = act_search;
    item_icon(it, IMG_BUILTIN, "search", NULL);
    it = ui_item(l, "random", "Random", NULL);
    it->activate = act_random;
    it->submenu = true;
    item_icon(it, IMG_BUILTIN, "store", NULL);
    static const char *const order[][2] = {{"ps3", "PlayStation 3"}, {"ps2", "PlayStation 2"}, {"ps1", "PlayStation"},
                                           {"windows", "Windows"}};
    for (unsigned s = 0; s < G_N_ELEMENTS(order); s++) {
        const char *name = games_system_name(order[s][0]);
        it = ui_item(l, order[s][0], strcmp(name, order[s][0]) ? name : order[s][1], NULL);
        it->arg = g_strdup(order[s][0]);
        it->activate = act_system;
        it->submenu = true;
        item_icon(it, IMG_BUILTIN, "game-folder", NULL);
    }
    it = ui_item(l, "sources", "Sources", NULL);
    it->activate = act_sources;
    it->submenu = true;
    item_icon(it, IMG_BUILTIN, "setting", NULL);
}

static void act_store(Item *it) { ui_push("store", it->title, populate_store, NULL); }

void store_add_entry(Level *l)
{
    if (!have_program(TOOL))
        return;
    Item *it = ui_item(l, "store", "Store", NULL);
    it->submenu = true;
    it->activate = act_store;
    item_icon(it, IMG_BUILTIN, "store", NULL);
}
