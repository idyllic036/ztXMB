/* The XMB's own curve [measured: vsh.self 0x3981ec, "mode 5"]: every 1/60 s
 * a value covers the share k of what is left. In closed form that works for
 * any frame rate, and a new target can be given at any moment. */
#ifndef ZRN_XMB_ANIM_H
#define ZRN_XMB_ANIM_H
#include <math.h>
#include <stdbool.h>

typedef struct { float x, to, rate; } Spring;

/* Rate for a move that the original gives "ms" milliseconds. */
static inline float ease_rate(float ms)
{
    float n = floorf(ms * 0.06f);
    float k = 1 / ((fmaxf(n, 5) - 5) / 3 + 2.2f);
    return -60 * logf(1 - k);
}

static inline void spring_set(Spring *s, float x, float ms)
{
    s->x = s->to = x;
    s->rate = ease_rate(ms);
}

static inline void spring_step(Spring *s, float dt)
{
    s->x = s->to + (s->x - s->to) * expf(-s->rate * dt);
    if (fabsf(s->x - s->to) < 0.0008f)
        s->x = s->to;
}

static inline bool spring_done(const Spring *s) { return s->x == s->to; }
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
/* The original's other curves by number; t = elapsed / duration. */
static inline float mode1(float t) { return sqrtf(clamp01(t)); }
static inline float mode3(float t) { return 0.5f - 0.5f * cosf(clamp01(t) * (float)M_PI); }
/* Mode 4, for moves of 250 ms and more: like mode 5, but slower. */
static inline float mode4(float t, float seconds)
{
    float k = 1 / ((seconds * 60 - 15) * 0.217f + 3.775f);
    return t <= 0 ? 0 : fminf(1, 1 - powf(1 - k, t * seconds * 60));
}
static inline float smooth01(float t)
{
    t = clamp01(t);
    return t * t * (3 - 2 * t);
}
#endif
