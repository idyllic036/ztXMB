/* Timeline anim_gameboot, see "Start-up" in docs/xmb-spec.md. The game is
 * started when the logo leaves: its window would otherwise cover it. */
#include "gameboot.h"
#include "anim.h"
#include "app.h"
#include "apps.h"
#include "audio.h"
#include "gfx.h"
#include "images.h"
#include "ui.h"
#include "util.h"
#include <glib.h>

#define LOGO "icons/custom_render_plugin.tex_ps3logo.png"
#define LOGO_IN 0.5f
#define LOGO_IN_S 0.863f
#define LOGO_OUT 1.6f
#define LOGO_OUT_S 0.174f
#define FINISHED 2.8f
#define BACK_S 0.4f

static struct {
    char **argv, *name;
    double t0;
    bool running, waiting;   /* waiting: the game is not started yet */
    double stopped;
    float left[2];           /* background mix when it stopped */
} G = {.stopped = -100};

static float now(void) { return (float)(app.now - G.t0); }

bool gameboot_running(void) { return G.running; }
bool gameboot_locked(void) { return G.running && now() < FINISHED; }

void gameboot_start(const char *const *argv, const char *name)
{
    if (!asset_tex(LOGO)) {
        launch_argv(argv, NULL, name);
        return;
    }
    g_strfreev(G.argv);
    g_free(G.name);
    G.argv = g_strdupv((char **)argv);
    G.name = g_strdup(name);
    G.t0 = app.now;
    G.running = G.waiting = true;
    ui_launching(name);
    if (config_int("boot_sound", 1))
        audio_play(SND_GAMEBOOT);
}

void gameboot_step(void)
{
    if (!G.running || !G.waiting || now() < LOGO_OUT + LOGO_OUT_S)
        return;
    G.waiting = false;
    if (!launch_argv((const char *const *)G.argv, NULL, G.name))
        ui_launch_done(); /* a dialog says why */
}

void gameboot_presets(float mix[2])
{
    if (G.running) { /* blend times: 0.25 s and 1.25 s */
        mix[0] = smooth01(now() / 0.25f);
        mix[1] = smooth01((now() - 0.5f) / 1.25f);
        return;
    }
    float k = 1 - smooth01((float)(app.now - G.stopped) / BACK_S);
    mix[0] = G.left[0] * k;
    mix[1] = G.left[1] * k;
}

void gameboot_stop(void)
{
    if (!G.running)
        return;
    gameboot_presets(G.left);
    G.running = G.waiting = false;
    G.stopped = app.now;
}

void gameboot_draw(int w, int h)
{
    const Tex *t = G.running ? asset_tex(LOGO) : NULL;
    float at = now(), out = mode1((at - LOGO_OUT) / LOGO_OUT_S);
    float alpha = mode3((at - LOGO_IN) / LOGO_IN_S) * (1 - out);
    if (!t || alpha <= 0.002f)
        return;
    float k = lerpf(0.938f, 1, mode4((at - LOGO_IN) / LOGO_IN_S, LOGO_IN_S));
    k = lerpf(k, 1.284f, out) * fminf(w / 1920.0f, h / 1080.0f);
    float lw = t->w * k, lh = t->h * k;
    gfx_tex(t, (w - lw) / 2, (h - lh) / 2, lw, lh, WHITE(alpha));
}
