/* The program that is open behind the menu, and leaving it. */
#ifndef ZRN_XMB_RUNNING_H
#define ZRN_XMB_RUNNING_H
#include "ui.h"
void running_add_items(Level *l);   /* "Quit Game" while something is open */
bool running_is_game(const char *title);
#endif
