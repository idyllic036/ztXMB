#include "files.h"
#include "drives.h"
#include "games.h"
#include "notify.h"
#include "pages.h"
#include "stream.h"
#include "ui_state.h"
#include "util.h"
#include <string.h>
#include <sys/stat.h>

#define TOOL "zrn-files"
#define TR(id, def) tr("explore_plugin_full/" id, def)
#define WAIT TR("msg_wait", "Please wait...")
#define FAILED "The operation could not be performed."

typedef enum { COPY, MOVE, DELETE } Op;

/* What is to be copied or moved while the destination is being chosen. */
static struct { Op op; GPtrArray *src; int depth; } pending;

/* What is running. */
static struct {
    Op op;
    GPtrArray *src;
    char *dest, *why;
    Stream *stream;
    bool cancelled, said_no;
} job;

static bool changeable(const char *path) { return have_program(TOOL) && !drives_readonly(path); }

static GPtrArray *one(const char *path)
{
    GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(a, g_strdup(path));
    return a;
}

/* ---- running copy, move, delete --------------------------------------- */

static void job_line(const char *line, void *unused)
{
    (void)unused;
    char *text = g_utf8_make_valid(line, -1);
    Json *j = json_parse(text);
    g_free(text);
    if (!strcmp(json_str(j, "event", ""), "progress")) {
        double total = json_num(j, "total", 0);
        if (!job.cancelled)
            progress_update(total > 0 ? json_num(j, "done", 0) / total : -1, json_str(j, "name", ""));
    } else if (json_get(j, "ok")) {
        job.said_no = !json_true(j, "ok");
        g_free(job.why);
        job.why = g_strdup(json_str(j, "why", NULL));
    }
    json_free(j);
}

/* The folders in which something has changed, or may have. */
static void reload(void)
{
    if (job.dest)
        media_reload(job.dest, NULL);
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (unsigned i = 0; job.op != COPY && i < job.src->len; i++) {
        media_forget(job.src->pdata[i]);
        char *dir = g_path_get_dirname(job.src->pdata[i]);
        if (g_hash_table_add(seen, dir))
            media_reload(dir, NULL);
    }
    g_hash_table_destroy(seen);
    games_refresh(); /* it may have been a game */
}

static void job_done(bool ok, void *unused)
{
    static const char *const done[][2] = {{"explore_plugin_full/msg_copied", "Copy completed."},
                                          {"explore_plugin_full/msg_smoved", "Move completed."},
                                          {"explore_plugin_full/msg_deleted", "Delete completed."}};
    static const char *const failed[][2] = {
        {"explore_plugin_full/msg_error_copy", "An error occurred during the copy operation."},
        {"explore_plugin_full/msg_error_smove", "An error occurred during the move operation."},
        {"explore_plugin_full/msg_error_del", "An error occurred during the delete operation."}};
    (void)unused;
    job.stream = NULL;
    page_close();
    dialog_close(); /* perhaps the question whether to cancel */
    ok = ok && !job.said_no;
    char *text = ok ? g_strdup(tr(done[job.op][0], done[job.op][1]))
                    : g_strdup_printf("%s\n%s", tr(failed[job.op][0], failed[job.op][1]), job.why ? job.why : "");
    if (app.mode == MODE_HIDDEN)
        notify(ok ? "info" : "caution", text);
    else if (ok || !job.cancelled)
        dialog_message(NULL, g_strchomp(text));
    g_free(text);
    reload();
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
    dialog_confirm(NULL, job.op == COPY ? TR("msg_copy_cancel_ask", "Do you want to cancel the copy operation?")
                         : job.op == MOVE ? TR("msg_smove_cancel_ask", "Do you want to cancel the move operation?")
                                          : "Do you want to cancel the delete operation?",
                   NULL, do_cancel, NULL, 0);
}

/* Takes src. */
static void run(Op op, GPtrArray *src, const char *dest)
{
    static const char *const verb[] = {"copy", "move", "delete"};
    if (job.stream) { /* its page is in front, so this does not happen */
        g_ptr_array_free(src, TRUE);
        return;
    }
    char *to = g_strdup(dest);
    if (job.src)
        g_ptr_array_free(job.src, TRUE);
    g_free(job.dest);
    g_free(job.why);
    job.op = op;
    job.src = src;
    job.dest = to;
    job.why = NULL;
    job.cancelled = job.said_no = false;
    GPtrArray *a = g_ptr_array_new();
    g_ptr_array_add(a, TOOL);
    g_ptr_array_add(a, (char *)verb[op]);
    if (to)
        g_ptr_array_add(a, to);
    for (unsigned i = 0; i < src->len; i++)
        g_ptr_array_add(a, src->pdata[i]);
    g_ptr_array_add(a, NULL);
    const char *const *argv = (const char *const *)a->pdata;
    if (!proc_pretend(argv)) {
        progress_show(op == COPY ? TR("msg_copying", "Copying...\nPlease wait.")
                      : op == MOVE ? TR("msg_smoving", "Moving...\nPlease wait.")
                                   : TR("msg_deleting", "Deleting...\nPlease wait."), ask_cancel);
        job.stream = stream_start(argv, STREAM_PLAIN, NULL, job_line, job_done, NULL);
        if (!job.stream)
            job_done(false, NULL);
    }
    g_ptr_array_free(a, TRUE);
}

/* ---- choosing the destination ----------------------------------------- */

static void act_home(Item *it) { media_push(it->num, it->arg, it->title); }

static void dest_populate(Level *l)
{
    const char *hint = TR("msg_smove_destination_select", "Select a destination.");
    Item *it = ui_item(l, "home", "Home Folder", hint);
    it->arg = g_strdup(g_get_home_dir());
    it->num = MEDIA_FOLDERS;
    it->submenu = true;
    it->activate = act_home;
    item_icon(it, IMG_BUILTIN, "folder", NULL);
    unsigned first = l->items->len;
    drives_add_items(l, MEDIA_FOLDERS);
    for (unsigned i = first; i < l->items->len; i++) {
        it = l->items->pdata[i];
        g_free(it->sub);
        it->sub = g_strdup(hint);
    }
}

/* Takes src. */
static void choose_dest(Op op, GPtrArray *src)
{
    if (pending.src)
        g_ptr_array_free(pending.src, TRUE);
    pending.op = op;
    pending.src = src;
    pending.depth = ui.depth;
    ui_push("files:dest", op == COPY ? TR("msg_copy", "Copy") : TR("msg_smove", "Move"), dest_populate, NULL);
}

static void act_paste(Item *it)
{
    if (!pending.src)
        return;
    GPtrArray *src = g_steal_pointer(&pending.src);
    char *dest = g_strdup(it->arg);
    ui_pop_to(pending.depth);
    run(pending.op, src, dest);
    g_free(dest);
}

bool files_is_source(MediaKind k, const char *path)
{
    if (k == MEDIA_FOLDERS && pending.src)
        for (unsigned i = 0; i < pending.src->len; i++)
            if (!strcmp(pending.src->pdata[i], path))
                return true;
    return false;
}

void files_add_paste(Level *l, const char *folder)
{
    if (!pending.src)
        return;
    char *from = g_path_get_dirname(pending.src->pdata[0]), *sub = media_name(folder);
    /* Moving something to where it is would do nothing. */
    if (pending.op == COPY || strcmp(from, folder)) {
        Item *it = ui_item(l, "paste", pending.op == COPY ? "Copy Here" : "Move Here", sub);
        it->arg = g_strdup(folder);
        it->activate = act_paste;
        item_icon(it, IMG_BUILTIN, "add", NULL);
        files_note(l, MEDIA_FOLDERS, folder);
    }
    g_free(from);
    g_free(sub);
}

/* ---- several at once -------------------------------------------------- */

static void add_row(const char *name, const char *path, bool dir, guint64 size, void *user)
{
    (void)user;
    char *s = dir ? g_strdup(TR("msg_folder", "Folder")) : format_size(size);
    select_add(name, s, NULL, path, false);
    g_free(s);
}

static void ask_delete(GPtrArray *src);

static void several_done(const GPtrArray *rows, const char *arg)
{
    GPtrArray *src = g_ptr_array_new_with_free_func(g_free);
    for (unsigned i = 0; i < rows->len; i++) {
        const SelectRow *r = rows->pdata[i];
        if (r->on)
            g_ptr_array_add(src, g_strdup(r->arg));
    }
    if (*arg == 'd')
        ask_delete(src);
    else
        choose_dest(COPY, src);
}

static void several(const char *path, int op)
{
    char *dir = g_path_get_dirname(path);
    select_begin(op == DELETE ? "Select the files and folders to delete." : "Select the files and folders to copy.",
                 true, several_done, op == DELETE ? "d" : "c");
    media_each(dir, add_row, NULL);
    select_show(path, false);
    g_free(dir);
}

/* ---- delete ----------------------------------------------------------- */

static GPtrArray *doomed;

static void do_delete(const char *arg, int n)
{
    (void)arg, (void)n;
    if (doomed)
        run(DELETE, g_steal_pointer(&doomed), NULL);
}

/* Takes src. */
static void ask_delete(GPtrArray *src)
{
    if (doomed)
        g_ptr_array_free(doomed, TRUE);
    doomed = src;
    struct stat st;
    bool many = src->len > 1, dir = !many && lstat(src->pdata[0], &st) == 0 && S_ISDIR(st.st_mode);
    const char *text = many ? TR("msg_del_titles_ask",
                                 "The selected titles will be deleted.\nAre you sure you want to continue?")
                       : dir ? TR("msg_del_titlefolder_ask", "The folder and all titles in the folder will be "
                                  "deleted.\nAre you sure you want to continue?")
                             : TR("msg_del_title_ask",
                                  "The title will be deleted.\nAre you sure you want to continue?");
    char *name = many ? g_strdup_printf("%u files and folders", src->len) : media_name(src->pdata[0]);
    char *body = g_strdup_printf("Deleted files cannot be restored.\n%s", text);
    dialog_confirm(name, body, NULL, do_delete, NULL, 0);
    g_free(name);
    g_free(body);
}

/* ---- names ------------------------------------------------------------ */

/* u: the folder. The answer's path is made fit for display, so only its last
 * part is used; the folder's own name may not be valid text. */
static void named(bool ok, const char *out, void *u)
{
    char *dir = u;
    if (proc_said_ok(ok, out)) {
        Json *j = json_parse(out);
        const char *path = json_str(j, "path", NULL);
        char *name = path ? g_path_get_basename(path) : NULL;
        media_reload(dir, name);
        g_free(name);
        json_free(j);
    } else {
        dialog_message(NULL, proc_error(out, FAILED));
        media_reload(dir, NULL);
    }
    g_free(dir);
}

static void do_rename(const char *name, const char *path)
{
    char *before = media_name(path);
    if (strcmp(before, name)) /* also when the old name was not valid text */
        proc_change(ARGV(TOOL, "rename", path, name), 60000, named, g_path_get_dirname(path));
    g_free(before);
}

static void rename_entry(const char *path, int n)
{
    (void)n;
    char *name = media_name(path);
    text_show("Rename", name, do_rename, path);
    g_free(name);
}

static void do_mkdir(const char *name, const char *folder)
{
    proc_change(ARGV(TOOL, "mkdir", folder, name), 60000, named, g_strdup(folder));
}

static void new_folder(const char *folder, int unused)
{
    (void)unused;
    char *name = NULL;
    char **part = g_strsplit(TR("msg_folder_name_new", "New Folder %1"), "%1", 2);
    for (int n = 1; n < 1000; n++) { /* the first number that is free */
        g_free(name);
        char number[16];
        g_snprintf(number, sizeof number, "%d", n);
        name = g_strconcat(part[0], number, part[1], NULL);
        char *path = g_build_filename(folder, name, NULL);
        bool there = g_file_test(path, G_FILE_TEST_EXISTS);
        g_free(path);
        if (!there)
            break;
    }
    text_show(TR("msg_folder_name", "Folder Name"), name, do_mkdir, folder);
    g_strfreev(part);
    g_free(name);
}

/* ---- entries ---------------------------------------------------------- */

static void copy_or_move(const char *path, int op) { choose_dest(op, one(path)); }
static void delete_one(const char *path, int n) { (void)n; ask_delete(one(path)); }

static void options(Item *it)
{
    char *dir = g_path_get_dirname(it->arg);
    bool change = changeable(it->arg);
    if (have_program(TOOL))
        panel_add(TR("msg_copy", "Copy"), false, copy_or_move, it->arg, COPY);
    if (change) {
        panel_add(TR("msg_smove", "Move"), false, copy_or_move, it->arg, MOVE);
        panel_add("Rename", false, rename_entry, it->arg, 0);
        panel_add(TR("msg_del", "Delete"), false, delete_one, it->arg, 0);
    }
    if (have_program(TOOL))
        panel_add(TR("msg_copy_plural", "Copy Multiple"), false, several, it->arg, COPY);
    if (change) {
        panel_add(TR("msg_del_plural", "Delete Multiple"), false, several, it->arg, DELETE);
        panel_add(TR("msg_create_newfolder", "Create New Folder"), false, new_folder, dir, 0);
    }
    panel_add(TR("msg_sort", "Sort By"), false, media_sort_panel, NULL, it->num);
    panel_add(TR("msg_info", "Information"), false, media_info, it->arg, 0);
    g_free(dir);
}

/* Beside entries that are not files: arg is the folder. */
static void folder_options(Item *it)
{
    if (changeable(it->arg))
        panel_add(TR("msg_create_newfolder", "Create New Folder"), false, new_folder, it->arg, 0);
}

static void dest_options(Item *it)
{
    char *dir = g_path_get_dirname(it->arg);
    if (changeable(dir))
        panel_add(TR("msg_create_newfolder", "Create New Folder"), false, new_folder, dir, 0);
    g_free(dir);
}

void files_note(Level *l, MediaKind k, const char *folder)
{
    if (k < MEDIA_FILES)
        return;
    Item *it = l->items->pdata[l->items->len - 1];
    g_free(it->arg);
    it->arg = g_strdup(folder);
    it->options = folder_options;
}

static void act_file(Item *it)
{
    struct stat st;
    MediaKind k = media_kind(it->title);
    if (stat(it->arg, &st) != 0 || !S_ISREG(st.st_mode) || k == MEDIA_FILES)
        media_info(it->arg, 0);
    else if (k == MEDIA_GAME)
        games_ask_add(it->arg, 0);
    else
        media_open(it->arg, k);
}

void files_item(Item *it, guint64 size)
{
    static const char *const icon[] = {"file-photo", "file-music", "file-video", "game-file", "file"};
    if (it->num == MEDIA_FOLDERS) {
        it->options = dest_options;
        return;
    }
    it->options = options;
    if (it->submenu)
        return;
    it->activate = act_file;
    item_icon(it, IMG_BUILTIN, icon[media_kind(it->title)], NULL);
    char *s = format_size(size), *sub = g_strdup_printf("%s   %s", it->sub, s);
    g_free(it->sub);
    it->sub = sub;
    g_free(s);
}

/* ---- the first column ------------------------------------------------- */

static void home_options(Item *it) { panel_add(TR("msg_info", "Information"), false, media_info, it->arg, 0); }

static void root_populate(Level *l)
{
    Item *it = ui_item(l, "home", "Home Folder", NULL);
    it->arg = g_strdup(g_get_home_dir());
    it->num = MEDIA_FILES;
    it->submenu = true;
    it->activate = act_home;
    it->options = home_options;
    item_icon(it, IMG_BUILTIN, "folder", NULL);
    drives_add_items(l, MEDIA_FILES);
}

static void act_root(Item *it) { ui_push("files:root", it->title, root_populate, NULL); }

void files_add_entry(Level *l)
{
    Item *it = ui_item(l, "files", "File Manager", NULL);
    it->submenu = true;
    it->activate = act_root;
    item_icon(it, IMG_BUILTIN, "file-manager", NULL);
}
