/* The original's background as a texture: C face of wave-original/. Needs a
 * current OpenGL 4.2 core context. After a failure every call does nothing. */
#ifndef ZRN_XMB_WAVE_SCENE_H
#define ZRN_XMB_WAVE_SCENE_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double month;            /* 1..13, the fraction blends into the next month */
    double hour;             /* 0..24 */
    bool own_colour;
    float colour[3];         /* instead of the month's, 0..1 */
    float small_screen;      /* 0..1, the console's particle rule for low outputs */
    struct { const char *preset; float weight; } layer[4]; /* laid over the hour's */
} SceneLook;

/* dir holds reference/, shaders/ and cpu/ (see docs/shell.md). */
bool wave_scene_init(const char *dir, double month, double hour);
/* Moves on by dt seconds and draws. 0 = failed, else a w x h texture with its
 * first row at the bottom. Leaves its own GL state behind. */
unsigned wave_scene_draw(int w, int h, double dt, const SceneLook *look);

#ifdef __cplusplus
}
#endif
#endif
