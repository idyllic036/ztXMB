/* Icon theme lookup after the freedesktop.org Icon Theme Specification. */
#include "images.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>

typedef struct { char *dir; int size, max; bool scalable, symbolic; } Sub;
typedef struct { char *name; GPtrArray *roots, *subs; } Theme;

static GPtrArray *themes; /* Theme*, in lookup order */
static GMutex lock;

static GPtrArray *bases(void)
{
    GPtrArray *b = g_ptr_array_new();
    g_ptr_array_add(b, g_build_filename(g_get_home_dir(), ".icons", NULL));
    g_ptr_array_add(b, g_build_filename(g_get_user_data_dir(), "icons", NULL));
    for (const char *const *d = g_get_system_data_dirs(); *d; d++)
        g_ptr_array_add(b, g_build_filename(*d, "icons", NULL));
    return b;
}

static void add_theme(const char *name, GPtrArray *base, int depth)
{
    if (!name || !*name || depth > 6 || strchr(name, '/'))
        return;
    for (unsigned i = 0; i < themes->len; i++)
        if (!strcmp(((Theme *)themes->pdata[i])->name, name))
            return;
    Theme *t = g_new0(Theme, 1);
    t->name = g_strdup(name);
    t->roots = g_ptr_array_new();
    t->subs = g_ptr_array_new();
    GKeyFile *kf = NULL;
    for (unsigned i = 0; i < base->len; i++) {
        char *root = g_build_filename(base->pdata[i], name, NULL);
        if (!g_file_test(root, G_FILE_TEST_IS_DIR)) {
            g_free(root);
            continue;
        }
        g_ptr_array_add(t->roots, root);
        char *idx = g_build_filename(root, "index.theme", NULL);
        if (!kf) {
            kf = g_key_file_new();
            g_key_file_set_list_separator(kf, ',');
            if (!g_key_file_load_from_file(kf, idx, 0, NULL))
                g_clear_pointer(&kf, g_key_file_free);
        }
        g_free(idx);
    }
    if (!t->roots->len) {
        g_ptr_array_free(t->roots, TRUE);
        g_ptr_array_free(t->subs, TRUE);
        g_free(t->name);
        g_free(t);
        return;
    }
    g_ptr_array_add(themes, t);
    if (!kf)
        return;
    const char *lists[] = {"Directories", "ScaledDirectories"};
    for (int l = 0; l < 2; l++) {
        char **dirs = g_key_file_get_string_list(kf, "Icon Theme", lists[l], NULL, NULL);
        for (char **d = dirs; d && *d; d++) {
            Sub *s = g_new0(Sub, 1);
            char *type = g_key_file_get_string(kf, *d, "Type", NULL);
            int scale = MAX(1, g_key_file_get_integer(kf, *d, "Scale", NULL));
            s->dir = g_strdup(*d);
            s->size = g_key_file_get_integer(kf, *d, "Size", NULL) * scale;
            s->max = g_key_file_get_integer(kf, *d, "MaxSize", NULL) * scale;
            s->scalable = type && !strcmp(type, "Scalable");
            s->symbolic = strstr(*d, "symbolic") != NULL;
            g_free(type);
            g_ptr_array_add(t->subs, s);
        }
        g_strfreev(dirs);
    }
    char **inh = g_key_file_get_string_list(kf, "Icon Theme", "Inherits", NULL, NULL);
    for (char **i = inh; i && *i; i++)
        if (strcmp(*i, "hicolor"))
            add_theme(*i, base, depth + 1);
    g_strfreev(inh);
    g_key_file_free(kf);
}

static char *ini_value(const char *file, const char *group, const char *key)
{
    char *path = g_build_filename(g_get_user_config_dir(), file, NULL), *v = NULL;
    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path, 0, NULL))
        v = g_key_file_get_string(kf, group, key, NULL);
    g_key_file_free(kf);
    g_free(path);
    return v;
}

static void load_themes(void)
{
    themes = g_ptr_array_new();
    GPtrArray *base = bases();
    char *wish[] = {config_str("icon_theme", ""),
                    ini_value("gtk-3.0/settings.ini", "Settings", "gtk-icon-theme-name"),
                    ini_value("kdeglobals", "Icons", "Theme")};
    for (int i = 0; i < 3; i++) {
        if (!themes->len)
            add_theme(wish[i], base, 0);
        g_free(wish[i]);
    }
    add_theme("hicolor", base, 0);
    add_theme("breeze", base, 0);
    add_theme("Papirus", base, 0);
    add_theme("Adwaita", base, 0);
    g_ptr_array_set_free_func(base, g_free);
    g_ptr_array_free(base, TRUE);
}

static int badness(const Sub *s, int px, bool svg)
{
    int b;
    if (svg)
        /* A drawing made for 16 px is often a flat glyph. */
        b = s->scalable && s->max > 64 ? 0 : s->size >= 48 ? 1 : 100 + (48 - s->size) * 10;
    else
        b = s->size >= px ? 2 + (s->size - px) / 8 : 4 + (px - s->size) * 4;
    return b + (s->symbolic ? 5000 : 0);
}

static char *find_in(const Theme *t, const char *name, int px)
{
    char *best = NULL;
    int best_bad = 1 << 30;
    for (unsigned i = 0; i < t->subs->len; i++) {
        const Sub *s = t->subs->pdata[i];
        for (int svg = 0; svg < 2; svg++) {
            int bad = badness(s, px, svg);
            if (bad >= best_bad)
                continue;
            for (unsigned r = 0; r < t->roots->len; r++) {
                char *p = g_strdup_printf("%s/%s/%s.%s", (char *)t->roots->pdata[r], s->dir,
                                          name, svg ? "svg" : "png");
                if (g_file_test(p, G_FILE_TEST_EXISTS)) {
                    g_free(best);
                    best = p;
                    best_bad = bad;
                    break;
                }
                g_free(p);
            }
        }
    }
    return best;
}

char *icontheme_find(const char *name, int px)
{
    if (!name || !*name)
        return NULL;
    if (g_path_is_absolute(name))
        return g_strdup(name);
    if (strchr(name, '/'))
        return NULL;
    char *plain = g_strdup(name); /* some files say "foo.png" */
    if (g_str_has_suffix(plain, ".png") || g_str_has_suffix(plain, ".svg") ||
        g_str_has_suffix(plain, ".xpm"))
        plain[strlen(plain) - 4] = 0;

    g_mutex_lock(&lock);
    if (!themes)
        load_themes();
    g_mutex_unlock(&lock);

    char *hit = NULL;
    for (unsigned i = 0; i < themes->len && !hit; i++)
        hit = find_in(themes->pdata[i], plain, px);
    const char *ext[] = {"png", "svg"};
    for (const char *const *d = g_get_system_data_dirs(); *d && !hit; d++)
        for (int e = 0; e < 2 && !hit; e++) {
            char *p = g_strdup_printf("%s/pixmaps/%s.%s", *d, plain, ext[e]);
            if (g_file_test(p, G_FILE_TEST_EXISTS))
                hit = p;
            else
                g_free(p);
        }
    g_free(plain);
    return hit;
}
