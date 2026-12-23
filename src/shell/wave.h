/* The moving background: gradient, translucent ribbon, sparkles. */
#ifndef ZRN_XMB_WAVE_H
#define ZRN_XMB_WAVE_H
#include "gfx.h"

typedef struct {
    const Tex *day, *night;  /* gradients of the month from the assets, or NULL */
    float night_mix;         /* 0 day .. 1 night */
    Color base;              /* used when there are no gradients */
    float level;             /* brightness of base for the hour */
    const Tex *picture;      /* a wallpaper instead of all of it, or NULL */
    float bright;            /* strength of the ribbon */
    float alpha;             /* opacity over a running app, 1 = none there */
    float fade;              /* 0 black .. 1, at start-up */
} WaveLook;

bool wave_init(void);
void wave_draw(int w, int h, double t, const WaveLook *look);
Color wave_month_colour(int month);          /* 0 = January */
float wave_day_level(int hour, int minute);
/* How much of the night gradient shows at an hour of the day. */
float wave_night_mix(float hour);
#endif
