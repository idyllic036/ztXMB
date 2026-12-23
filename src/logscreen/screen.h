/* The grid of text and its pixels (XRGB8888, any memory). */
#ifndef ZRN_LOG_SCREEN_H
#define ZRN_LOG_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

struct font;

struct screen {
	struct font *font;
	int width, height; /* pixels */
	int cw, ch, cols, rows, x0, y0;
	uint32_t *want, *shown; /* rows * cols cells */
	uint32_t *strip;        /* pixels of one text row */
};

struct strip_rect { int x1, y1, x2, y2; };

bool screen_init(struct screen *s, int width, int height);
void screen_finish(struct screen *s);
void screen_clear(struct screen *s);
/* The next draw writes every pixel. */
void screen_forget(struct screen *s);
/* Scroll up by one and put this row at the bottom. */
void screen_add(struct screen *s, const uint32_t *row);
/* Writes the changed cells to `pixels`. Returns the number of changed
 * rectangles, at most one per row; `out` has room for `rows`. */
int screen_draw(struct screen *s, uint8_t *pixels, int pitch,
	struct strip_rect *out);

#endif
