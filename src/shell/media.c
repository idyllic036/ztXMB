#include "media.h"
#include "app.h"
#include "apps.h"
#include "status.h"
#include "util.h"
#include <string.h>
#include <sys/stat.h>

typedef struct { char *name, *path; bool dir; gint64 mtime; guint64 size; } Entry;

typedef struct {
    MediaKind kind;
    char *path;
    GPtrArray *entries;  /* NULL while it is read for the first time */
    bool failed, busy;
} Dir;

static GHashTable *dirs;             /* "kind:path" -> Dir */
static bool by_date[MEDIA_COUNT];
static PanelFn pick_fn;

static const char *const exts[MEDIA_COUNT] = {
    " jpg jpeg png ",
    " mp3 flac ogg oga opus m4a aac wav wma aiff aif ape mka mpc wv ",
    " mp4 mkv webm avi mov m4v mpg mpeg ts m2ts mts wmv flv ogv 3gp vob ",
    " exe msi iso cso chd bin cue pbp gcm rvz wbfs wad ciso gcz m3u elf pkg pup rom rap ",
};
static const char *const kind_name[] = {"photo", "music", "video", "game"};
static const char *const file_icon[] = {"file-photo", "file-music", "file-video", "file"};
static const char *const folder_icon[] = {"folder-photo", "folder-music", "folder-video", "folder"};

char *format_size(guint64 b) { return g_format_size(b); }

char *format_time(gint64 t)
{
    GDateTime *d = g_date_time_new_from_unix_local(t);
    if (!d)
        return g_strdup("");
    char *day = status_format_date(d), *clock = status_format_clock(d);
    char *s = g_strdup_printf("%s %s", day, clock);
    g_free(day);
    g_free(clock);
    g_date_time_unref(d);
    return s;
}

/* ---- reading a folder (worker thread) --------------------------------- */

static bool wanted(MediaKind k, const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot || strlen(dot) > 6 || !dot[1])
        return false;
    char *low = g_ascii_strdown(dot + 1, -1), *pat = g_strdup_printf(" %s ", low);
    bool hit = strstr(exts[k], pat) != NULL;
    g_free(low);
    g_free(pat);
    return hit;
}

static void entry_free(void *p)
{
    Entry *e = p;
    g_free(e->name);
    g_free(e->path);
    g_free(e);
}

typedef struct { MediaKind kind; char *path; GPtrArray *out; } Read;

static void read_work(void *p)
{
    Read *r = p;
    GDir *d = g_dir_open(r->path, 0, NULL);
    if (!d)
        return;
    r->out = g_ptr_array_new_with_free_func(entry_free);
    const char *n;
    while ((n = g_dir_read_name(d)) && r->out->len < 5000) {
        if (n[0] == '.')
            continue;
        char *path = g_build_filename(r->path, n, NULL);
        struct stat st;
        bool ok = stat(path, &st) == 0;
        bool dir = ok && S_ISDIR(st.st_mode);
        if (!ok || (!dir && (!S_ISREG(st.st_mode) || !wanted(r->kind, n)))) {
            g_free(path);
            continue;
        }
        Entry *e = g_new0(Entry, 1);
        *e = (Entry){g_filename_display_name(n), path, dir, st.st_mtime, st.st_size};
        g_ptr_array_add(r->out, e);
    }
    g_dir_close(d);
}

static char *dir_key(MediaKind k, const char *path)
{
    return g_strdup_printf("dir:%s:%s", kind_name[k], path);
}

static void read_done(void *p)
{
    Read *r = p;
    char *key = dir_key(r->kind, r->path);
    Dir *d = g_hash_table_lookup(dirs, key);
    if (d->entries)
        g_ptr_array_free(d->entries, TRUE);
    d->entries = r->out;
    d->failed = !r->out;
    d->busy = false;
    ui_rebuild(key);
    ui_rebuild("cat:");
    g_free(key);
    g_free(r->path);
    g_free(r);
}

static Dir *dir_get(MediaKind k, const char *path, bool reload)
{
    if (!dirs)
        dirs = g_hash_table_new(g_str_hash, g_str_equal);
    char *key = dir_key(k, path);
    Dir *d = g_hash_table_lookup(dirs, key);
    bool fresh = !d;
    if (fresh) {
        d = g_new0(Dir, 1);
        d->kind = k;
        d->path = g_strdup(path);
        g_hash_table_insert(dirs, key, d);
    } else {
        g_free(key);
    }
    if ((fresh || reload) && !d->busy) {
        Read *r = g_new0(Read, 1);
        r->kind = k;
        r->path = g_strdup(path);
        d->busy = true;
        job_run(read_work, read_done, r);
    }
    return d;
}

/* ---- items ------------------------------------------------------------ */

static void open_file(const char *path, int kind)
{
    char *name = g_path_get_basename(path);
    if (kind == MEDIA_PHOTO)
        open_with("photo_command", have_program("imv") ? "imv" : "mpv --image-display-duration=inf",
                  path, name);
    else if (kind == MEDIA_MUSIC)
        open_with("music_command", "mpv --force-window=immediate", path, name);
    else
        open_with("video_command", "mpv", path, name);
    g_free(name);
}

static void act_file(Item *it)
{
    if (pick_fn && it->num == MEDIA_GAME) {
        PanelFn fn = pick_fn;
        char *path = g_strdup(it->arg);
        fn(path, 0);
        g_free(path);
        return;
    }
    open_file(it->arg, it->num);
}

static void show_info(const char *path, int kind)
{
    struct stat st;
    char *base = g_filename_display_basename(path), *dir = g_path_get_dirname(path);
    dialog_info(base, NULL);
    if (stat(path, &st) == 0) {
        char *when = format_time(st.st_mtime), *size = format_size(st.st_size);
        dialog_line("Updated", when);
        if (S_ISREG(st.st_mode))
            dialog_line("Size", size);
        g_free(when);
        g_free(size);
    }
    (void)kind;
    dialog_line("Location", dir);
    g_free(dir);
    g_free(base);
}

static void set_sort(const char *arg, int v)
{
    (void)arg;
    by_date[v / 2] = v % 2;
    ui_rebuild("dir:");
    ui_rebuild("cat:");
}

static void do_reload(const char *arg, int n)
{
    (void)arg, (void)n;
    media_refresh();
}

static void sort_panel(const char *arg, int kind)
{
    (void)arg;
    panel_begin("Sort By");
    panel_add("Title", !by_date[kind], set_sort, NULL, kind * 2);
    panel_add("Date", by_date[kind], set_sort, NULL, kind * 2 + 1);
    panel_show();
}

static void act_dir(Item *it);

static void file_options(Item *it)
{
    if (!it->submenu)
        panel_add(it->num == MEDIA_PHOTO ? "Display" : "Play", false, open_file, it->arg, it->num);
    panel_add("Sort By", false, sort_panel, NULL, it->num);
    panel_add("Refresh", false, do_reload, NULL, 0);
    panel_add(tr("explore_plugin_full/msg_info", "Information"), false, show_info, it->arg, it->num);
}

static int cmp(const void *a, const void *b, void *date)
{
    const Entry *x = *(Entry *const *)a, *y = *(Entry *const *)b;
    if (x->dir != y->dir)
        return x->dir ? -1 : 1;
    if (date && x->mtime != y->mtime)
        return x->mtime > y->mtime ? -1 : 1;
    return g_utf8_collate(x->name, y->name);
}

static void add_entries(Level *l, MediaKind k, const char *path)
{
    Dir *d = dir_get(k, path, false);
    if (!d->entries) {
        ui_note(l, d->failed ? tr("system_plugin/msg_error_cannot_access_folder", "The folder could not be accessed.")
                             : tr("explore_plugin_full/msg_wait", "Please wait..."));
        return;
    }
    g_ptr_array_sort_with_data(d->entries, cmp, GINT_TO_POINTER((int)by_date[k]));
    for (unsigned i = 0; i < d->entries->len; i++) {
        const Entry *e = d->entries->pdata[i];
        char *when = format_time(e->mtime);
        Item *it = ui_item(l, e->path, e->name, when);
        g_free(when);
        it->arg = g_strdup(e->path);
        it->num = k;
        it->options = k == MEDIA_GAME ? NULL : file_options;
        it->submenu = e->dir;
        it->activate = e->dir ? act_dir : act_file;
        if (e->dir)
            item_icon(it, IMG_BUILTIN, folder_icon[k], NULL);
        else if (k == MEDIA_PHOTO)
            item_icon(it, IMG_PHOTO, e->path, file_icon[k]);
        else if (k == MEDIA_VIDEO)
            item_icon(it, IMG_VIDEO, e->path, file_icon[k]);
        else
            item_icon(it, IMG_BUILTIN, file_icon[k], NULL);
        /* Titles are shown without the extension, as the XMB does. */
        char *dot = e->dir || k == MEDIA_GAME ? NULL : strrchr(it->title, '.');
        if (dot && dot != it->title)
            *dot = 0;
    }
    if (!d->entries->len)
        ui_note(l, tr("explore_plugin_full/msg_error_no_title", "There are no titles."));
}

static void populate_dir(Level *l)
{
    int k = l->arg[0] - '0';
    add_entries(l, k, l->arg + 1);
}

static void push_dir(MediaKind k, const char *path, const char *title)
{
    char *key = dir_key(k, path), *arg = g_strdup_printf("%d%s", k, path);
    dir_get(k, path, true);
    ui_push(key, title, populate_dir, arg);
    g_free(key);
    g_free(arg);
}

static void act_dir(Item *it) { push_dir(it->num, it->arg, it->title); }

static const char *root_of(MediaKind k)
{
    static const GUserDirectory u[] = {G_USER_DIRECTORY_PICTURES, G_USER_DIRECTORY_MUSIC,
                                       G_USER_DIRECTORY_VIDEOS};
    const char *p = k < MEDIA_GAME ? g_get_user_special_dir(u[k]) : NULL;
    return p && strcmp(p, g_get_home_dir()) ? p : NULL;
}

void media_root(MediaKind k, Level *l)
{
    const char *p = root_of(k);
    if (p && g_file_test(p, G_FILE_TEST_IS_DIR))
        add_entries(l, k, p);
    else
        ui_note(l, tr("explore_plugin_full/msg_error_no_title", "There are no titles."));
}

void media_refresh(void)
{
    if (!dirs)
        return;
    GHashTableIter it;
    void *v;
    g_hash_table_iter_init(&it, dirs);
    while (g_hash_table_iter_next(&it, NULL, &v))
        dir_get(((Dir *)v)->kind, ((Dir *)v)->path, true);
}

void media_pick(MediaKind k, const char *title, const char *dir, PanelFn fn)
{
    pick_fn = fn;
    push_dir(k, dir, title);
}
