/* Keyboard Controller Settings: profile list -> rows of action and key ->
 * "Press the key to assign". Answers of zrn-padmap are read leniently: a list
 * may be one JSON array or one value per line, a value a string or an object. */
#include "padmap.h"
#include "settings.h"
#include "util.h"
#include <string.h>

#define TOOL "zrn-padmap"

static Json *profiles, *actions, *shown;  /* shown: the opened profile */
static char *profile;                     /* its name */
static char *want_action;                 /* being assigned */
static char *new_key;

bool padmap_available(void) { return have_program(TOOL); }

static const char *name_of(const Json *j)
{
    if (j->type == J_STR)
        return j->str;
    const char *n = json_str(j, "name", NULL);
    return n ? n : json_str(j, "id", json_str(j, "profile", json_str(j, "action", "")));
}

/* ---- loading ---- */

static void got_profiles(bool ok, const char *out, void *u)
{
    (void)u;
    if (!ok)
        return;
    json_free(profiles);
    profiles = json_records(out);
    ui_rebuild("set:pads");
}

static void got_actions(bool ok, const char *out, void *u)
{
    (void)u;
    if (!ok)
        return;
    json_free(actions);
    actions = json_records(out);
    ui_rebuild("set:pad:");
}

static void got_show(bool ok, const char *out, void *u)
{
    char *name = u;
    if (ok && !g_strcmp0(name, profile)) {
        json_free(shown);
        shown = json_parse(out);
        ui_rebuild("set:pad:");
    }
    g_free(name);
}

static void refresh(void)
{
    proc_run(ARGV(TOOL, "profiles"), 5000, got_profiles, NULL);
    if (!actions)
        proc_run(ARGV(TOOL, "actions"), 5000, got_actions, NULL);
    if (profile)
        proc_run(ARGV(TOOL, "show", profile), 5000, got_show, g_strdup(profile));
}

static void changed(bool ok, const char *out, void *u)
{
    (void)u;
    if (!ok)
        dialog_message(NULL, proc_error(out, "The setting could not be changed."));
    refresh();
}

/* ---- the binding table of the opened profile ---- */

static const Json *table(void)
{
    static const char *const names[] = {"bindings", "keys", "map", "actions"};
    for (unsigned i = 0; shown && i < G_N_ELEMENTS(names); i++)
        if (json_get(shown, names[i]))
            return json_get(shown, names[i]);
    return shown;
}

/* Text of the key(s) of row j: "W", ["W","UP"] or {"key": ..}. */
static char *key_text(const Json *j)
{
    if (!j)
        return NULL;
    if (j->type == J_STR)
        return *j->str ? g_strdup(j->str) : NULL;
    if (j->type == J_OBJ) {
        const Json *k = json_get(j, "label");
        return key_text(k ? k : json_get(j, "key") ? json_get(j, "key") : json_get(j, "keys"));
    }
    if (j->type != J_ARR)
        return NULL;
    GString *s = g_string_new(NULL);
    for (unsigned i = 0; i < j->kids->len; i++) {
        char *t = key_text(j->kids->pdata[i]);
        if (t)
            g_string_append_printf(s, "%s%s", s->len ? ", " : "", t);
        g_free(t);
    }
    return g_string_free(s, s->len == 0);
}

static char *pretty_key(char *k)
{
    if (k && g_str_has_prefix(k, "KEY_"))
        memmove(k, k + 4, strlen(k + 4) + 1);
    return k;
}

static const char *action_label(const char *id)
{
    for (unsigned i = 0; actions && i < actions->kids->len; i++) {
        const Json *a = actions->kids->pdata[i];
        const char *aid = a->type == J_STR ? a->str
                        : json_str(a, "id", json_str(a, "action", json_str(a, "name", "")));
        if (!strcmp(aid, id) && a->type == J_OBJ)
            return json_str(a, "label", json_str(a, "title", json_str(a, "name", id)));
    }
    return id;
}

static const char *row_action(const Json *row)
{
    return row->key ? row->key : json_str(row, "action", json_str(row, "id", ""));
}

/* ---- assigning a key ---- */

static void do_set(const char *arg, int n)
{
    (void)arg, (void)n;
    proc_change(ARGV(TOOL, "set", profile, want_action, new_key), 5000, changed, NULL);
}

static void captured(bool ok, const char *out, void *u)
{
    (void)u;
    dialog_capture_done();
    dialog_close();
    g_free(new_key);
    Json *j = json_parse(out);
    new_key = j && j->type == J_OBJ ? g_strdup(json_str(j, "key", "")) : g_strstrip(g_strdup(out));
    if (j && j->type == J_STR) {
        g_free(new_key);
        new_key = g_strdup(j->str);
    }
    json_free(j);
    if (!ok || !*new_key)
        return; /* nothing pressed in time */
    const Json *t = table();
    for (unsigned i = 0; t && t->kids && i < t->kids->len; i++) {
        const Json *row = t->kids->pdata[i];
        char *k = key_text(row);
        bool same = k && !g_ascii_strcasecmp(pretty_key(k), g_str_has_prefix(new_key, "KEY_")
                                                                ? new_key + 4 : new_key);
        g_free(k);
        if (same && strcmp(row_action(row), want_action)) {
            char *body = g_strdup_printf("This key is already assigned to [%s].\n"
                                         "Do you want to continue?", action_label(row_action(row)));
            dialog_confirm(action_label(want_action), body, NULL, do_set, NULL, 0);
            g_free(body);
            return;
        }
    }
    do_set(NULL, 0);
}

static void act_assign(Item *it)
{
    g_free(want_action);
    want_action = g_strdup(it->arg);
    char *body = g_strdup_printf("%s\n\nPress the key to assign.\n"
                                 "To cancel, wait without pressing a key.", it->title);
    dialog_capture(body);
    g_free(body);
    if (app.offscreen)
        return; /* tests show the screen; nothing is captured */
    proc_run(ARGV(TOOL, "capture"), 12000, captured, NULL);
}

/* ---- screens ---- */

static void do_reset(const char *p, int n)
{
    (void)n;
    proc_change(ARGV(TOOL, "reset", p), 5000, changed, NULL);
}

static void ask_reset(const char *p, int n)
{
    (void)n;
    dialog_confirm(p, "The key assignments will be restored to the default settings.\n"
                   "Are you sure you want to continue?", NULL, do_reset, p, 0);
}

static void act_reset(Item *it) { ask_reset(it->arg, 0); }

static void do_copy(const char *p, int n)
{
    (void)n;
    char *name = NULL;
    for (int i = 2; !name; i++) { /* first free "name N" */
        name = g_strdup_printf("%s-%d", p, i);
        for (unsigned k = 0; profiles && k < profiles->kids->len; k++)
            if (!strcmp(name_of(profiles->kids->pdata[k]), name)) {
                g_clear_pointer(&name, g_free);
                break;
            }
    }
    proc_change(ARGV(TOOL, "copy", p, name), 5000, changed, NULL);
    g_free(name);
}

static void profile_options(Item *it)
{
    panel_add("Copy", false, do_copy, it->arg, 0);
    panel_add(SYS("msg_init_setting", "Restore Default Settings"), false, ask_reset, it->arg, 0);
}

static void rows_populate(Level *l)
{
    const Json *t = table();
    for (unsigned i = 0; t && t->kids && i < t->kids->len; i++) {
        const Json *row = t->kids->pdata[i];
        const char *id = row_action(row);
        if (!*id || (row->key && !strcmp(row->key, "name")))
            continue;
        char *k = pretty_key(key_text(row));
        const char *label = row->type == J_OBJ ? json_str(row, "title", action_label(id)) : action_label(id);
        set_row(l, id, label, NULL, k ? k : "Not Assigned", act_assign)->arg = g_strdup(id);
        g_free(k);
    }
    if (!l->items->len) {
        ui_note(l, WAIT_TEXT);
        return;
    }
    Item *it = set_row(l, "reset", SYS("msg_init_setting", "Restore Default Settings"),
                       "Restores all keys of this profile.", NULL, act_reset);
    it->arg = g_strdup(l->arg);
}

static void act_profile(Item *it)
{
    g_free(profile);
    profile = g_strdup(it->arg);
    g_clear_pointer(&shown, json_free);
    char *key = g_strconcat("set:pad:", profile, NULL);
    ui_push(key, it->title, rows_populate, it->arg);
    g_free(key);
    refresh();
}

static void profiles_populate(Level *l)
{
    for (unsigned i = 0; profiles && i < profiles->kids->len; i++) {
        const Json *p = profiles->kids->pdata[i];
        const char *id = name_of(p);
        Item *it = ui_item(l, id, p->type == J_OBJ ? json_str(p, "title", id) : id,
                           p->type == J_OBJ ? json_str(p, "description", NULL) : NULL);
        it->arg = g_strdup(id);
        it->submenu = true;
        it->activate = act_profile;
        it->options = profile_options;
        item_icon(it, IMG_BUILTIN, "keyboard", NULL);
    }
    if (!l->items->len)
        ui_note(l, WAIT_TEXT);
}

void padmap_open(void)
{
    g_clear_pointer(&profile, g_free);
    ui_push("set:pads", "Keyboard Controller Settings", profiles_populate, NULL);
    refresh();
}

/* ---- per game ---- */

static char *game;

static void do_assign(const char *p, int n)
{
    (void)n;
    proc_change(ARGV(TOOL, "assign", game, p), 5000, changed, NULL);
}

static void choose(const char *current)
{
    panel_begin("Keyboard Controller Profile");
    for (unsigned i = 0; profiles && i < profiles->kids->len; i++) {
        const Json *p = profiles->kids->pdata[i];
        const char *id = name_of(p);
        panel_add(p->type == J_OBJ ? json_str(p, "title", id) : id, !strcmp(id, current), do_assign, id, 0);
    }
    panel_show();
}

static void got_for_game(bool ok, const char *out, void *current)
{
    got_profiles(ok, out, NULL);
    if (app.mode != MODE_HIDDEN)
        choose(current);
    g_free(current);
}

void padmap_choose_for_game(const char *id, const char *current)
{
    g_free(game);
    game = g_strdup(id);
    if (profiles)
        choose(current);
    else
        proc_run(ARGV(TOOL, "profiles"), 5000, got_for_game, g_strdup(current));
}

void padmap_pause(bool pause)
{
    if (padmap_available())
        proc_change(ARGV(TOOL, pause ? "pause" : "resume"), 3000, NULL, NULL);
}
