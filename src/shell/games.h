/* The Game column: everything zrn-games knows, plus native Linux games. */
#ifndef ZRN_XMB_GAMES_H
#define ZRN_XMB_GAMES_H
#include "ui.h"
void games_refresh(void);
void games_populate(Level *l);            /* the category */
bool games_have_systems(void);
void games_systems_populate(Level *l);    /* Settings > Game Settings */
#endif
