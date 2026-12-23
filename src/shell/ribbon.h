/* The simple background, used when the original's parameters are missing. */
#ifndef ZRN_XMB_RIBBON_H
#define ZRN_XMB_RIBBON_H
#include "wave.h"

bool ribbon_init(void);
void ribbon_draw(int h, double t, const WaveLook *look);
#endif
