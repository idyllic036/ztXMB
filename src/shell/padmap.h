/* Accessory Settings > Keyboard Controller Settings, on top of zrn-padmap. */
#ifndef ZRN_XMB_PADMAP_H
#define ZRN_XMB_PADMAP_H
#include "ui.h"
bool padmap_available(void);
void padmap_open(void);                       /* the profile list */
void padmap_choose_for_game(const char *game_id, const char *current);
void padmap_pause(bool pause);                /* menu opened / closed over a game */
#endif
