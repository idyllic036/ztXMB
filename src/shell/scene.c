#include "scene.h"
#include "anim.h"
#include "app.h"
#include "apps.h"
#include "audio.h"
#include "boot.h"
#include "games.h"
#include "gamepad.h"
#include "media.h"
#include "metrics.h"
#include "notify.h"
#include "padmap.h"
#include "settings.h"
#include "status.h"
#include "text.h"
#include "ui_state.h"
#include "users.h"
#include "util.h"
#include "wave.h"
#include <string.h>

App app;

static Spring cover;       /* 1 = opaque background, 0 = over an app */
static double wave_time;

time_t app_walltime(void) { return time(NULL) + app.time_offset; }

/* ---- the columns ---- */

static void photo_populate(Level *l) { media_root(MEDIA_PHOTO, l); apps_add_folder(l, COL_PHOTO); }
static void music_populate(Level *l) { media_root(MEDIA_MUSIC, l); apps_add_folder(l, COL_MUSIC); }
static void video_populate(Level *l) { media_root(MEDIA_VIDEO, l); apps_add_folder(l, COL_VIDEO); }

static void net_populate(Level *l)
{
    apps_add_browsers(l);
    apps_add_folder(l, COL_NETWORK);
    if (!l->items->len)
        ui_note(l, tr("explore_plugin_full/msg_error_no_title", "There are no titles."));
}

static gboolean every_second(void *unused)
{
    static int n;
    (void)unused;
    if (app.mode != MODE_HIDDEN && ++n % 5 == 0)
        status_poll();
    power_tick();
    return G_SOURCE_CONTINUE;
}

bool scene_init(bool boot)
{
    metrics_load();
    theme_load();
    if (!gfx_init() || !wave_init())
        return false;
    text_init();
    ui_init();
    status_poll();
    static const struct { const char *key, *id, *title, *icon; Populate p; } cats[] = {
        {"cat:users", "xmb_ingame/msg_user", "Users", "users", users_populate},
        {"cat:settings", "xmb_ingame/msg_setting", "Settings", "settings", settings_populate},
        {"cat:photo", "xmb_ingame/msg_photo", "Photo", "photo", photo_populate},
        {"cat:music", "xmb_ingame/msg_music", "Music", "music", music_populate},
        {"cat:video", "xmb_ingame/msg_video", "Video", "video", video_populate},
        {"cat:game", "xmb_ingame/msg_game", "Game", "game", games_populate},
        {"cat:network", "xmb_ingame/msg_net", "Network", "network", net_populate},
    };
    for (unsigned i = 0; i < G_N_ELEMENTS(cats); i++)
        ui_add_category(cats[i].key, tr(cats[i].id, cats[i].title), cats[i].icon, cats[i].p);
    ui_select_category("cat:game", NULL);
    ui.cat_pos.x = ui.cat_pos.to;
    spring_set(&cover, 1, M.MS_VISIBLE);
    apps_scan();
    games_refresh();
    power_refresh();
    audio_set_muted(!config_int("sounds", 1));
    boot_init(boot);
    g_timeout_add_seconds(1, every_second, NULL);
    return true;
}

/* ---- modes ---- */

static void apply_input(void)
{
    gamepad_set_active(app.mode != MODE_HIDDEN, app.mode == MODE_OVERLAY);
}

void app_set_mode(Mode mode)
{
    Mode old = app.mode;
    if (mode == old)
        return;
    app.mode = mode;
    if (mode != MODE_HIDDEN)
        status_poll();
    if (mode == MODE_OVERLAY && old == MODE_HIDDEN) {
        padmap_pause(true);
        /* The running program is at the top of the Game column. */
        ui_rebuild("cat:game");
        ui_select_category("cat:game", "running");
    }
    if (old == MODE_OVERLAY)
        padmap_pause(false);
    cover.to = mode == MODE_HOME;
    if (old == MODE_HIDDEN)
        cover.x = mode == MODE_HOME;
    ui_mode_changed(mode);
    apply_input();
    if (app.on_mode)
        app.on_mode(mode);
}

void app_menu_toggle(void)
{
    boot_skip();
    if (app.mode == MODE_HIDDEN)
        app_set_mode(MODE_OVERLAY);
    else if (app.mode == MODE_OVERLAY)
        app_set_mode(MODE_HIDDEN);
}

void app_state_changed(unsigned running, const char *id, const char *title)
{
    unsigned before = app.running;
    app.running = running;
    g_free(app.app_id);
    g_free(app.app_title);
    app.app_id = g_strdup(id);
    app.app_title = g_strdup(title);
    ui_rebuild("cat:game");
    if (running > before) {
        /* A dialog of the running program does not close the menu over it. */
        bool wanted = ui.launching || app.mode == MODE_HOME;
        ui_launch_done();
        boot_skip();
        if (wanted)
            app_set_mode(MODE_HIDDEN);
    } else if (!running && before) {
        app_set_mode(MODE_HOME);
        games_refresh();
        media_refresh();
    }
}

/* ---- frames ---- */

bool scene_visible(void)
{
    return app.mode != MODE_HIDDEN || !spring_done(&ui.visible) || ui.visible.x > 0.004f || notify_active();
}

void scene_step(double now)
{
    static bool started;
    float dt = started ? (float)(now - app.now) : 0;
    started = true;
    /* After a pause (hidden, suspended) go on as if nothing had happened. */
    dt = CLAMP(dt, 0, 0.1f);
    app.now = now;
    wave_time += dt;
    boot_step();
    spring_step(&cover, dt);
    ui_step(dt);
}

/* Presets of the ribbon by hour, cross-faded [measured: custom_render_plugin
 * 0x11600, table 0x9c98c]. Only the brightness differs visibly here. */
static float preset_brightness(float h)
{
    const float n = M.WAVE_NIGHT, y = M.WAVE_DAWN, d = M.WAVE_DAY, k = M.WAVE_DUSK;
    const float key[][2] = {{0, n}, {1, n}, {5, y}, {7, y}, {11, d}, {13, d}, {17, k}, {19, k}, {23, n}, {24, n}};
    for (unsigned i = 1; i < G_N_ELEMENTS(key); i++)
        if (h <= key[i][0])
            return lerpf(key[i - 1][1], key[i][1], (h - key[i - 1][0]) / (key[i][0] - key[i - 1][0]));
    return n;
}

static void look_at(WaveLook *k, int w, int h)
{
    GDateTime *t = g_date_time_new_from_unix_local(app_walltime());
    int month = theme.month ? theme.month : g_date_time_get_month(t);
    int hour = g_date_time_get_hour(t), minute = g_date_time_get_minute(t);
    g_date_time_unref(t);
    char day[32], night[32];
    g_snprintf(day, sizeof day, "wave.month.day.%02d", month);
    g_snprintf(night, sizeof night, "wave.month.night.%02d", month);
    k->night_mix = wave_night_mix(hour + minute / 60.0f);
    k->level = wave_day_level(hour, minute);
    k->bright = preset_brightness(hour + minute / 60.0f);
    if (theme.own_colour) {
        k->base = (Color){theme.r, theme.g, theme.b, 1};
    } else {
        k->base = wave_month_colour(month - 1);
        k->day = asset_tex(day);
        k->night = asset_tex(night);
    }
    if (theme.background == BG_PICTURE)
        k->picture = image_wallpaper(theme.picture, MAX(w, h));
}

void scene_draw(int w, int h, bool menu)
{
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    gfx_begin(w, h);
    float shown = ui.visible.x; /* fades out when an app takes over */
    WaveLook k = {.fade = boot_background()};
    k.alpha = lerpf(M.OVERLAY_ALPHA * shown, 1, cover.x);
    if (k.alpha > 0.004f) {
        look_at(&k, w, h);
        k.bright *= 0.35f + 0.65f * k.fade;
        if (app.mode != MODE_HOME || cover.x < 1)
            k.fade *= lerpf(0.55f, 1, cover.x); /* darker, so that text stays readable */
        wave_draw(w, h, wave_time, &k);
    }
    if (menu) {
        boot_draw(w, h);
        ui_draw(w, h, boot_menu());
    }
    gfx_flush();
    text_collect(app.now);
    image_collect(app.now);
}

void scene_button(int b, bool repeat)
{
    if (boot_locked()) {
        if (!repeat)
            boot_skip();
        return;
    }
    ui_button(b, repeat);
}
