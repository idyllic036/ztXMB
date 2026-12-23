/* Log text to screen cells. Plain functions on plain data, unit-tested. */
#ifndef ZRN_LOG_TEXT_H
#define ZRN_LOG_TEXT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A cell is a code point and a colour. The right half of a wide character is
 * CELL_TAIL. */
#define CELL(ch, col) ((uint32_t)(ch) | (uint32_t)(col) << 24)
#define CELL_CH(c) ((c) & 0x1fffff)
#define CELL_COL(c) ((c) >> 24)
#define CELL_TAIL 1

enum { COL_TIME, COL_SOURCE, COL_ERROR, COL_WARNING, COL_NOTICE, COL_INFO,
	COL_DEBUG, COL_MARK, COL_COUNT };

#define TEXT_MAX 4096 /* code points kept of one message */

struct span { size_t start, len; };

/* Printable code points and '\n' only: escape sequences, control and
 * direction characters go, bad UTF-8 becomes U+FFFD, tabs become spaces, and
 * of text overwritten with '\r' the last version stays. Any bytes are fine.
 * A text longer than `max` ends in an ellipsis. */
size_t text_clean(const char *in, size_t n, uint32_t *out, size_t max);

/* Columns on the screen: 0 (combining, not drawn), 1 or 2. */
int text_width(uint32_t cp);

/* Cut into rows of at most `cols` columns, at spaces where that is sensible.
 * Returns the number of rows (at least 1, at most `max`); *more says whether
 * text was left over. */
int text_wrap(const uint32_t *cp, size_t n, int cols, struct span *out,
	int max, bool *more);

/* One log entry as rows of `cols` cells: "HH:MM:SS source  text". `rows` has
 * room for max * cols cells. Returns the number of rows. */
int text_entry(const char *time, const char *source, const char *msg,
	size_t msg_len, int priority, int cols, uint32_t *rows, int max);

/* A line of our own in one row. */
void text_mark(const char *msg, int cols, uint32_t *row);

#endif
