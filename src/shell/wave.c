/* The background: the original's scene (wave_scene.h), or a simple ribbon
 * where its data or OpenGL 4.2 are missing, or a picture. */
#include "wave.h"
#include "images.h"
#include "metrics.h"
#include "ribbon.h"
#include "util.h"
#include "wave_scene.h"
#include <math.h>

static enum { UNTRIED, ORIGINAL, SIMPLE } kind;
static double passed = 1 / 60.0; /* seconds since it was last drawn; the first frame counts */

/* Month 1..12 and the part of it that has passed, as the console counts:
 * 29 February is the 28th [ps3-xmb, LocalClock.h]. */
double wave_month(int month, int day)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int n = days[month - 1];
    return month + (double)(MIN(day, n) - 1) / n;
}

/* Compiles some twenty shaders, so not before the background is wanted. */
static bool start(double month, double hour)
{
    char *file = gfx_desktop() ? asset_path("wave/data/shaders/manifest.json") : NULL;
    if (file) {
        char *shaders = g_path_get_dirname(file), *dir = g_path_get_dirname(shaders);
        if (wave_scene_init(dir, month, hour))
            kind = ORIGINAL;
        gfx_restore();
        g_free(dir);
        g_free(shaders);
        g_free(file);
    }
    if (kind != ORIGINAL)
        kind = SIMPLE;
    return kind == ORIGINAL || ribbon_init();
}

bool wave_init(const WaveLook *look)
{
    return look->picture || start(look->month, look->hour);
}

void wave_step(double dt)
{
    passed = fmin(passed + dt, 0.1);
}

static void draw_picture(int w, int h, const WaveLook *look)
{
    const Tex *p = look->picture; /* fill the screen, cut what is over */
    float k = fmaxf((float)w / p->w, (float)h / p->h);
    float cu = (1 - w / (p->w * k)) / 2, cv = (1 - h / (p->h * k)) / 2;
    gfx_rect(0, 0, w, h, BLACK(look->alpha));
    gfx_tex_uv(p, 0, 0, w, h, (float[4]){cu, cv, 1 - cu, 1 - cv},
               WHITE(look->fade * (1 - 0.2f * look->start[0]) * (1 - look->start[1]) * look->alpha));
    gfx_flush();
}

static bool draw_scene(int w, int h, const WaveLook *look)
{
    SceneLook s = {.month = look->month, .hour = look->hour, .own_colour = look->own_colour,
                   .colour = {look->base.r * look->level, look->base.g * look->level, look->base.b * look->level}};
    if (M.PARTICLE_HEIGHT_RULE > 0) /* [measured: xmb-spec.md 5.4] */
        s.small_screen = h >= 1080 ? 0 : h >= 720 ? 0.5f : 1;
    float fade = look->fade;
    if (look->booting) {
        /* Black to daylight to the present hour, as two layers over it. */
        float day = (1 - look->boot[1]) * look->boot[0];
        s.layer[0].preset = "coldboot1";
        s.layer[0].weight = day < 1 ? 1 - look->boot[1] / (1 - day) : 0;
        s.layer[1].preset = "coldboot2";
        s.layer[1].weight = day;
        fade = 1;
        if (look->boot[0] <= 0) /* moves from the start of the sequence on */
            passed = 0;
    }
    s.layer[2].preset = "gameboot2";
    s.layer[2].weight = look->start[0];
    s.layer[3].preset = "gameboot3";
    s.layer[3].weight = look->start[1];

    gfx_flush();
    Tex t = {wave_scene_draw(w, h, passed, &s), w, h};
    gfx_restore();
    passed = 0;
    if (!t.id)
        return false;
    glViewport(0, 0, w, h);
    gfx_tex_uv(&t, 0, 0, w, h, (float[4]){0, 1, 1, 0}, (Color){fade, fade, fade, look->alpha});
    gfx_flush();
    return true;
}

void wave_draw(int w, int h, double time, const WaveLook *look)
{
    if (look->picture) {
        draw_picture(w, h, look);
        return;
    }
    if (kind == UNTRIED)
        start(look->month, look->hour);
    if (kind == ORIGINAL && !draw_scene(w, h, look)) {
        kind = SIMPLE;
        ribbon_init();
    }
    if (kind == SIMPLE)
        ribbon_draw(h, time, look);
}

Color wave_month_colour(int month)
{
    static const float m[12][3] = MONTH_COLOURS;
    month = ((month % 12) + 12) % 12;
    return (Color){m[month][0], m[month][1], m[month][2], 1};
}

float wave_day_level(int hour, int minute)
{
    float day = (hour + minute / 60.0f) / 24.0f;
    float k = 0.5f - 0.5f * cosf(day * 2 * (float)M_PI);
    return M.NIGHT_LEVEL + (M.NOON_LEVEL - M.NIGHT_LEVEL) * k;
}

float wave_night_mix(float h)
{
    /* Hours measured in the background preset; the ramp is linear here. */
    float m;
    if (h < M.NIGHT2DAY_END)
        m = 1 - (h - M.NIGHT2DAY_BEGIN) / (M.NIGHT2DAY_END - M.NIGHT2DAY_BEGIN);
    else if (h < M.DAY2NIGHT_BEGIN)
        m = 0;
    else
        m = (h - M.DAY2NIGHT_BEGIN) / (M.DAY2NIGHT_END - M.DAY2NIGHT_BEGIN);
    return m < 0 ? 0 : m > 1 ? 1 : m;
}
