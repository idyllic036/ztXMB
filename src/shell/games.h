/* The Game column: everything zrn-games knows, plus native Linux games. */
#ifndef ZRN_XMB_GAMES_H
#define ZRN_XMB_GAMES_H
#include "ui.h"
void games_refresh(void);
void games_changed(void);                 /* show again what is known: a drive came or went */
bool games_searching(void);               /* one is on a drive that is being looked for */
void games_start(const char *id);          /* as with cross in its list */
void games_ask_add(const char *path, int unused); /* a file to the list; a PanelFn */
const char *games_system_name(const char *id);
void games_populate(Level *l);            /* the category */
bool games_have_systems(void);
void games_systems_populate(Level *l);    /* Settings > Game Settings */
#endif
