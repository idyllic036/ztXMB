#include "text.h"
#include "util.h"
#include "app.h"
#include <fontconfig/fontconfig.h>
#include <fontconfig/fcfreetype.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <string.h>

typedef struct { Text t; double used; } Entry;

static struct {
    PangoContext *ctx;
    char *family;
    int weight;
    GHashTable *cache;
    double last_sweep;
} T;

static void entry_free(void *p)
{
    Entry *e = p;
    gfx_free(&e->t.tex);
    gfx_free(&e->t.glow);
    g_free(e);
}

void text_init(void)
{
    char *asset = NULL;
    /* An extracted font wins; else a light humanist sans, else any sans. */
    char *dir = asset_path("fonts");
    GDir *d = dir ? g_dir_open(dir, 0, NULL) : NULL;
    if (d) {
        const char *name;
        while ((name = g_dir_read_name(d))) {
            char *p = g_build_filename(dir, name, NULL);
            if (g_str_has_suffix(name, ".ttf") || g_str_has_suffix(name, ".otf"))
                FcConfigAppFontAddFile(NULL, (const FcChar8 *)p);
            g_free(p);
        }
        g_dir_close(d);
        char *best = asset_role("font.ui");
        FcPattern *pat = best ? FcFreeTypeQuery((const FcChar8 *)best, 0, NULL, NULL) : NULL;
        FcChar8 *fam;
        if (pat && FcPatternGetString(pat, FC_FAMILY, 0, &fam) == FcResultMatch)
            asset = g_strdup((const char *)fam);
        if (pat)
            FcPatternDestroy(pat);
        g_free(best);
    }
    g_free(dir);
    char *chosen = config_str("font", "");
    if (*chosen)
        T.family = g_strdup(chosen);
    else if (asset)
        T.family = g_strdup_printf("%s, Noto Sans, sans-serif", asset);
    else
        T.family = g_strdup("Noto Sans, Open Sans, sans-serif");
    g_free(chosen);
    g_free(asset);
    T.weight = PANGO_WEIGHT_NORMAL;

    PangoFontMap *map = pango_cairo_font_map_new();
    T.ctx = pango_font_map_create_context(map);
    g_object_unref(map);
    pango_cairo_context_set_resolution(T.ctx, 72);
    pango_context_set_round_glyph_positions(T.ctx, FALSE);
    cairo_font_options_t *fo = cairo_font_options_create();
    cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
    cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_NONE);
    cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_OFF);
    pango_cairo_context_set_font_options(T.ctx, fo);
    cairo_font_options_destroy(fo);
    T.cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, entry_free);
}

/* White text on a soft black shadow; the glow is a second, blurred texture. */
static void rasterise(Text *t, PangoLayout *l, float px)
{
    PangoRectangle r; /* x: where a centred paragraph starts */
    pango_layout_get_extents(l, NULL, &r);
    t->w = (float)r.width / PANGO_SCALE;
    t->h = (float)r.height / PANGO_SCALE;
    t->base = (float)pango_layout_get_baseline(l) / PANGO_SCALE;
    t->pad = (int)ceilf(px * 0.45f) + 2;
    int w = (int)ceilf(t->w) + 2 * t->pad, h = (int)ceilf(t->h) + 2 * t->pad;
    w = MIN(w, 8192);
    h = MIN(h, 8192);
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    cairo_set_source_rgb(cr, 1, 1, 1);
    /* Whole-pixel baseline: crisp stems without hinting. */
    cairo_move_to(cr, t->pad - (float)r.x / PANGO_SCALE, t->pad + roundf(t->base) - t->base);
    pango_cairo_show_layout(cr, l);
    cairo_destroy(cr);
    cairo_surface_flush(s);
    uint8_t *d = cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s);

    uint8_t *a = g_malloc((size_t)w * h), *g = g_malloc((size_t)w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            a[y * w + x] = g[y * w + x] = d[y * stride + x * 4 + 3];
    blur_a8(a, w, h, MAX(1, (int)lroundf(px * 0.055f)));
    blur_a8(g, w, h, MAX(1, (int)lroundf(px * 0.12f)));
    int off = MAX(1, (int)lroundf(px * 0.05f));
    for (int y = h - 1; y >= 0; y--)
        for (int x = w - 1; x >= 0; x--) {
            uint8_t *p = d + y * stride + x * 4;
            int sh = y >= off && x >= off ? a[(y - off) * w + x - off] * 190 / 255 : 0;
            p[3] = p[3] + sh * (255 - p[3]) / 255; /* black: colour unchanged */
        }
    t->tex = gfx_upload(d, w, h, stride, false);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int v = MIN(255, g[y * w + x] * 3 / 2);
            memset(d + y * stride + x * 4, v, 4);
        }
    t->glow = gfx_upload(d, w, h, stride, false);
    g_free(a);
    g_free(g);
    cairo_surface_destroy(s);
}

const Text *text_get(const char *s, float px, float max_w, int lines, Align align)
{
    char *key = g_strdup_printf("%.2f/%.0f/%d/%d/%s", px, max_w, lines, align, s);
    Entry *e = g_hash_table_lookup(T.cache, key);
    if (e) {
        g_free(key);
    } else {
        e = g_new0(Entry, 1);
        PangoLayout *l = pango_layout_new(T.ctx);
        PangoFontDescription *f = pango_font_description_new();
        pango_font_description_set_family(f, T.family);
        pango_font_description_set_weight(f, T.weight);
        pango_font_description_set_absolute_size(f, px * PANGO_SCALE);
        pango_layout_set_font_description(l, f);
        pango_font_description_free(f);
        /* File names need not be UTF-8, nor free of line breaks. */
        char *ok = g_utf8_make_valid(s, -1);
        if (lines <= 1)
            g_strdelimit(ok, "\n\r\t", ' ');
        pango_layout_set_text(l, ok, -1);
        g_free(ok);
        pango_layout_set_single_paragraph_mode(l, lines <= 1);
        if (max_w > 0) {
            if (lines > 1) {
                pango_layout_set_width(l, max_w * PANGO_SCALE);
                pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
                pango_layout_set_height(l, -lines);
                pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
                pango_layout_set_line_spacing(l, 1.15f);
                pango_layout_set_alignment(l, align == ALIGN_CENTER ? PANGO_ALIGN_CENTER
                                              : align == ALIGN_RIGHT ? PANGO_ALIGN_RIGHT
                                                                     : PANGO_ALIGN_LEFT);
            } else {
                int w;
                pango_layout_get_size(l, &w, NULL);
                if (w > max_w * PANGO_SCALE) {
                    pango_layout_set_width(l, max_w * PANGO_SCALE);
                    pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
                }
            }
        }
        rasterise(&e->t, l, px);
        g_object_unref(l);
        g_hash_table_insert(T.cache, key, e);
    }
    e->used = app.now;
    return &e->t;
}

float text_draw_ex(const char *s, float px, float scale, float x, float y, float max_w,
                   Align align, Color c, float glow)
{
    if (!s || !*s || c.a <= 0.002f)
        return 0;
    const Text *t = text_get(s, px, max_w, 1, ALIGN_LEFT);
    float w = t->w * scale;
    if (align == ALIGN_CENTER)
        x -= w / 2;
    else if (align == ALIGN_RIGHT)
        x -= w;
    /* 0.36 em: half the height of the capitals. */
    float top = y + 0.36f * px * scale - (t->pad + roundf(t->base)) * scale;
    float left = x - t->pad * scale;
    if (scale == 1.0f) { /* at rest: whole pixels, so that it is sharp */
        top = roundf(top);
        left = roundf(left);
    }
    if (glow > 0)
        gfx_tex(&t->glow, left, top, t->glow.w * scale, t->glow.h * scale,
                (Color){1, 1, 1, glow * c.a});
    gfx_tex(&t->tex, left, top, t->tex.w * scale, t->tex.h * scale, c);
    return w;
}

float text_draw(const char *s, float px, float x, float y, float max_w, Align align, Color c)
{
    return text_draw_ex(s, px, 1, x, y, max_w, align, c, 0);
}

static gboolean stale(void *k, void *v, void *u)
{
    (void)k, (void)u;
    return app.now - ((Entry *)v)->used > 8;
}

void text_collect(double now)
{
    if (now - T.last_sweep < 2)
        return;
    T.last_sweep = now;
    if (g_hash_table_size(T.cache) > 150)
        g_hash_table_foreach_remove(T.cache, stale, NULL);
}
