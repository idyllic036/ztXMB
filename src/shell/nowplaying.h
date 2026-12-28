/* MPRIS Now Playing integration (Sone and other media players) for the Music column,
 * mini audio player HUD, album art caching, and track-change toast alerts. */
#ifndef ZRN_XMB_NOWPLAYING_H
#define ZRN_XMB_NOWPLAYING_H
#include "ui.h"

void nowplaying_init(void);
void nowplaying_tick(void);
void nowplaying_add_items(Level *l);
void nowplaying_draw_mini(int w, int h, float scale, float alpha);
bool nowplaying_is_playing(void);
void nowplaying_skip(int dir); /* dir > 0: Next track, dir < 0: Previous track */

#endif
