/* Every layout, timing and colour value of the shell lives here.
 *
 * Lengths are in pixels of a 1920x1080 reference screen and are multiplied by
 * the output scale (min(w/1920, h/1080)). FX_ values are fractions of
 * the output width. The comments say where a value comes from; see
 * docs/xmb-spec.md.
 *
 * These are defaults: they are read through the global M, and an asset
 * directory may override any of them by name in layout/shell-metrics.json. */
#ifndef ZRN_XMB_METRICS_H
#define ZRN_XMB_METRICS_H

#define SPARKLES 150

#define METRICS(X) \
    /* ---- cross ---- [measured: spec 2.1 to 2.3] */ \
    X(FX_CROSS,       0.29427f) /* 565 px: selected category and its items */ \
    X(CAT_Y,             280.0f) /* centre of the selected category icon */ \
    X(CAT_Y_REST,        290.0f) /* centre of the others */ \
    X(CAT_STEP,          200.0f) /* distance between categories */ \
    X(CAT_PUSH,           10.0f) /* extra beside the selected one */ \
    X(CAT_ICON,          112.0f) /* unselected category icon */ \
    X(CAT_ICON_SEL,      159.0f) /* selected category icon */ \
    X(CAT_LABEL_Y,       359.0f) /* baseline of the category name */ \
    X(CAT_ALPHA,          0.70f) /* unselected category opacity */ \
    X(ITEM_Y,            505.0f) /* centre of the selected row */ \
    X(ITEM_STEP,          80.0f) /* between unselected rows */ \
    X(ITEM_GAP,          175.0f) /* selected row to the next one */ \
    X(ITEM_ABOVE,        385.0f) /* to the row above the category icons */ \
    X(ITEM_ICON_SEL,     128.0f) /* [measured: texture; box 194x128] */ \
    X(ITEM_ICON,         53.76f) /* 0.42 of it [measured] */ \
    X(ITEM_PHOTO_W,      194.0f) /* photos, album art [measured] */ \
    X(ITEM_PHOTO_H,      128.0f) \
    X(ITEM_WIDE_W,       320.0f) /* games, videos [measured] */ \
    X(ITEM_WIDE_H,       176.0f) \
    X(PICTURE_FADE_S,     0.40f) /* new pictures fade in [measured] */ \
    X(ITEM_TEXT_DX,      187.0f) /* icon centre to the start of the title */ \
    X(ITEM_ALPHA,         0.45f) /* text of unselected rows */ \
    X(ITEM_ONE_UP,         5.0f) /* a single line sits this far up */ \
    X(ITEM_TITLE_UP,      28.0f) /* title baseline above the row centre */ \
    X(ITEM_SUB_DY,        18.0f) /* top of the second line below it */ \
    X(ITEM_TITLE_W,      964.0f) \
    X(ITEM_SUB_W,        900.0f) \
    X(FX_VALUE,         0.6600f) /* x of the value column [estimate] */ \
    X(FX_TEXT_END,      0.9500f) /* 1824 px: the 1728x972 safe area */ \
    /* ---- sub-menus ---- */ \
    X(LEVEL_SHIFT,       262.0f) /* the menu moves left per level [measured] */ \
    X(PANEL_SHIFT,        0.60f) /* ... and by this part for the options panel */ \
    X(PANEL_MENU,         0.40f) /* opacity of the menu beside the panel */ \
    /* ---- text sizes: Sony's sizes 0..5 [measured: grid entries 18..23] ---- */ \
    X(PX_CATEGORY,        21.0f) \
    X(PX_VALUE,           19.0f) /* [measured: third text] */ \
    X(PX_ITEM,            32.0f) \
    X(PX_SUB,             18.0f) \
    X(PX_CLOCK,           26.0f) /* [measured: indicator/clock] */ \
    X(PX_PANEL,           23.0f) /* [measured], times PANEL_NEAR */ \
    X(PX_TITLE,           23.0f) /* [measured: page_infobar/infotext1] */ \
    X(PX_DIALOG,          23.0f) /* [measured: spec 7.2] */ \
    X(PX_HINT,            21.0f) /* [measured: page_btnnavi labels] */ \
    /* ---- status plate [measured: page_xmb_indicator] ---- */ \
    X(STATUS_W,          560.0f) \
    X(STATUS_H,           82.0f) \
    X(STATUS_Y,           74.0f) /* top edge */ \
    X(CLOCK_X,          1790.0f) /* right end of the text */ \
    X(CLOCK_Y,           116.0f) /* its baseline */ \
    X(STATUS_ICON,        32.0f) \
    /* ---- side panel (options, settings values) ---- */ \
    /* [measured: spec 7.1]; the panel stands nearer to the camera, all its \
     * lengths are enlarged by PANEL_NEAR around the screen centre */ \
    X(PANEL_NEAR,        1.1658f) /* 2700 / (2700 - 384) */ \
    X(PANEL_VALUES_X,    300.0f) /* left edge from the centre: settings */ \
    X(PANEL_OPTIONS_X,   360.0f) /* ... options, at most */ \
    X(PANEL_END,          96.0f) /* room right of the longest option */ \
    X(PANEL_TEXT_DX,      15.0f) \
    X(PANEL_ROW,          40.0f) \
    X(PANEL_VALUES_Y,      7.0f) /* settings lists sit this far below */ \
    X(PANEL_VALUES_N,     21.0f) /* rows at once: settings */ \
    X(PANEL_OPTIONS_N,     7.0f) /* rows at once: options */ \
    X(PANEL_BASE,         0.60f) /* opacity of the black base [estimate] */ \
    X(PANEL_LIGHT,        0.35f) /* ... and of the light on it [estimate] */ \
    X(PANEL_PAD,          56.0f) /* slider [estimate] */ \
    /* ---- dialog and wizard [measured: page_infobar, page_btnnavi, \
     * plane_wizard_separation_*] ---- */ \
    X(LINE_TOP,          200.0f) \
    X(LINE_BOTTOM,       880.0f) \
    X(LINE_ALPHA,         0.50f) \
    X(BAR_ICON_X,        130.0f) \
    X(BAR_ICON_Y,        172.0f) \
    X(BAR_ICON,           46.0f) \
    X(BAR_TEXT_X,        163.0f) \
    X(BAR_TEXT_Y,        187.0f) /* baseline */ \
    X(HINT_X1,           735.0f) /* cross */ \
    X(HINT_X2,          1165.0f) /* circle */ \
    X(HINT_Y,            907.0f) /* icon centre */ \
    X(HINT_ICON,          30.0f) \
    X(HINT_TEXT_DX,       25.0f) \
    X(HINT_TEXT_Y,       915.0f) /* baseline */ \
    X(DIALOG_W,         1280.0f) \
    X(DIALOG_GAP,         50.0f) /* text to the buttons */ \
    X(DIALOG_APART,      120.0f) /* between two buttons */ \
    X(DIALOG_TEXT_AT_S,   0.25f) /* the text comes after the lines */ \
    /* ---- on-screen message [measured: page_notification] ---- */ \
    X(NOTE_X,           1280.0f) \
    X(NOTE_Y,             81.0f) \
    X(NOTE_W,            540.0f) \
    X(NOTE_H,            110.0f) \
    X(NOTE_ICON,          80.0f) \
    X(NOTE_TEXT_W,       410.0f) \
    X(NOTE_S,             5.0f) /* seconds on the screen */ \
    /* ---- motion: durations for ease_rate() ---- */ \
    X(MS_CATEGORY,       200.0f) /* [measured] */ \
    X(MS_ITEM,           200.0f) /* [measured] */ \
    X(MS_DEPTH,          200.0f) /* [measured] */ \
    X(MS_PANEL,          300.0f) /* [measured] */ \
    X(MS_DIALOG,         350.0f) /* [measured]; closing takes 200 */ \
    X(MS_VISIBLE,        300.0f) /* [measured: 200 ms * 1.5] */ \
    X(INTRO_BG_S,          1.2f) /* background fade at start */ \
    X(INTRO_MENU_AT_S,     0.7f) /* menu starts to appear */ \
    X(INTRO_MENU_S,        0.8f) \
    /* [measured: custom_render_plugin anim_coldboot2] */ \
    X(BOOT_BG_KEEP,       0.99f) /* black background: what is left of it after 1/60 s ... */ \
    X(BOOT_HOUR_AT_S,      4.0f) /* ... until here, then to the look of the hour ... */ \
    X(BOOT_HOUR_S,         7.5f) /* ... in this time */ \
    X(BOOT_MENU_S,         5.5f) /* menu appears, input unlocked */ \
    X(BOOT_SHORT_S,        2.4f) /* the same without logo assets */ \
    X(GLOW_PERIOD_S,       2.4f) /* pulse of the selected item */ \
    X(KEY_DELAY_MS,         320) /* pad auto-repeat */ \
    X(LAUNCH_FADE_S,      0.24f) /* the menu leaves [measured] */ \
    X(BUSY_X,            830.0f) /* from the centre [measured: page_busy] */ \
    X(BUSY_Y,            436.0f) \
    X(BUSY_SIZE,          36.0f) \
    X(LAUNCH_WAIT_S,      20.0f) /* longest wait for an app window */ \
    /* ---- background ------------------------------------------------------- */ \
    X(WAVE_CENTRE,       -0.10f) /* clip space, + is up */ \
    X(WAVE_DAY,        0.701917f) /* [measured: LINE1 BRIGHTNESS, preset day] */ \
    X(WAVE_NIGHT,          0.90f) /* [measured: the same, preset night] */ \
    X(WAVE_DAWN,        1.12108f) /* [measured: yoake] */ \
    X(WAVE_DUSK,           1.06f) /* [measured: higure] */ \
    X(WAVE_ALPHA,         0.62f) \
    /* 1: larger, fainter particles below 1080 lines, as the firmware does. The
     * approved reference pictures were made without it. */ \
    X(PARTICLE_HEIGHT_RULE, 0.0f) \
    X(OVERLAY_ALPHA,      0.74f) /* background opacity over a running app */ \
    /* [measured: override/day/BACKGROUND.mnu] hours */ \
    X(NIGHT2DAY_BEGIN,     0.0f) \
    X(NIGHT2DAY_END,   5.16611f) \
    X(DAY2NIGHT_BEGIN,  18.498f) \
    X(DAY2NIGHT_END,  20.3312f) \
    X(NIGHT_LEVEL,        0.42f) /* background brightness at 0:00 ... */ \
    X(NOON_LEVEL,         1.00f) /* ... and at 12:00 */

typedef struct {
#define X(name, def) float name;
    METRICS(X)
#undef X
} Metrics;

extern Metrics M;
void metrics_load(void); /* defaults, then the asset directory's overrides */

/* Month colours, January first. */
#define MONTH_COLOURS { \
    {0.72f, 0.74f, 0.78f}, /* silver     */ \
    {0.86f, 0.68f, 0.16f}, /* gold       */ \
    {0.52f, 0.72f, 0.18f}, /* lime       */ \
    {0.88f, 0.46f, 0.58f}, /* pink       */ \
    {0.14f, 0.56f, 0.22f}, /* green      */ \
    {0.58f, 0.44f, 0.80f}, /* lavender   */ \
    {0.10f, 0.66f, 0.70f}, /* turquoise  */ \
    {0.08f, 0.32f, 0.78f}, /* blue       */ \
    {0.40f, 0.16f, 0.62f}, /* purple     */ \
    {0.84f, 0.52f, 0.10f}, /* amber      */ \
    {0.50f, 0.32f, 0.18f}, /* brown      */ \
    {0.74f, 0.12f, 0.12f}  /* red        */ }

#endif
