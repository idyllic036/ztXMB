#include "text.h"

#include <string.h>

/* --- cleaning ---------------------------------------------------------- */

/* Decodes one character; always moves on by at least one byte. */
static uint32_t decode(const unsigned char *s, size_t n, size_t *used) {
	uint32_t c = s[0];
	*used = 1;
	if (c < 0x80) {
		return c;
	}
	int len = c >= 0xf0 && c < 0xf5 ? 4 : c >= 0xe0 && c < 0xf0 ? 3 :
		c >= 0xc2 && c < 0xe0 ? 2 : 0;
	if (!len) {
		return 0xfffd;
	}
	c &= 0xff >> (len + 1);
	for (int i = 1; i < len; i++) {
		if ((size_t)i >= n || (s[i] & 0xc0) != 0x80) {
			*used = i;
			return 0xfffd;
		}
		c = c << 6 | (s[i] & 0x3f);
	}
	*used = len;
	if ((len == 3 && c < 0x800) || (len == 4 && c < 0x10000) ||
			c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) {
		return 0xfffd;
	}
	return c;
}

static bool invisible(uint32_t c) {
	return (c >= 0x7f && c < 0xa0) || c == 0xad || c == 0x61c ||
		c == 0x180e || (c >= 0x200b && c <= 0x200f) ||
		(c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) ||
		(c >= 0xfe00 && c <= 0xfe0f) || c == 0xfeff ||
		(c >= 0xfff0 && c < 0xfffc) || (c & 0xfffe) == 0xfffe ||
		(c >= 0xe0000 && c <= 0xe0fff) || text_width(c) == 0;
}

size_t text_clean(const char *in, size_t n, uint32_t *out, size_t max) {
	const unsigned char *s = (const unsigned char *)in;
	enum { TEXT, ESC, CSI, STRING, STRING_ESC } st = TEXT;
	size_t len = 0, line = 0;
	bool cr = false;
	for (size_t i = 0, used; i < n; i += used) {
		uint32_t c = decode(s + i, n - i, &used);
		if (c == 0x1b) {
			st = st == STRING ? STRING_ESC : ESC;
			continue;
		}
		if (c == 0x18 || c == 0x1a) { /* cancels a sequence */
			st = TEXT;
			continue;
		}
		switch (st) {
		case STRING_ESC:
			if (c == '\\') {
				st = TEXT;
				continue;
			}
			/* the ESC ended the string and starts another sequence */
			__attribute__((fallthrough));
		case ESC:
			if (c == '[') {
				st = CSI;
				continue;
			} else if (c && c < 0x80 && strchr("]PX^_", c)) {
				st = STRING;
				continue;
			} else if (c >= 0x20 && c < 0x30) {
				st = ESC; /* intermediate byte */
				continue;
			}
			st = TEXT;
			if (c >= 0x30 && c < 0x7f) {
				continue;
			}
			break;
		case CSI:
			if (c >= 0x20 && c < 0x40) {
				continue;
			}
			st = TEXT;
			if (c >= 0x40 && c < 0x7f) {
				continue;
			}
			break;
		case STRING:
			if (c == 7 || c == 0x9c) {
				st = TEXT;
				continue;
			} else if (c != '\n') {
				continue;
			}
			st = TEXT; /* never closed: do not swallow the rest */
			break;
		case TEXT:
			break;
		}
		if (c == 0x9b) {
			st = CSI;
			continue;
		} else if (c == 0x90 || c == 0x98 || (c >= 0x9d && c <= 0x9f)) {
			st = STRING;
			continue;
		}
		if (c == '\r') {
			cr = true;
			continue;
		}
		int count = 1;
		if (c == '\t') {
			count = 8 - (len - line) % 8;
			c = ' ';
		} else if (c != '\n' && (c < 0x20 || invisible(c))) {
			continue;
		}
		if (cr && c != '\n') {
			len = line; /* a progress display writes over the line */
		}
		cr = false;
		while (count-- > 0) {
			if (len >= max) {
				if (max) {
					out[max - 1] = 0x2026;
				}
				return max;
			}
			out[len++] = c;
		}
		if (c == '\n') {
			line = len;
		}
	}
	while (len && (out[len - 1] == '\n' || out[len - 1] == ' ')) {
		len--;
	}
	return len;
}

/* --- layout ------------------------------------------------------------ */

int text_width(uint32_t c) {
	static const struct { uint32_t from, to; } zero[] = {
		{0x300, 0x36f}, {0x483, 0x489}, {0x591, 0x5bd}, {0x610, 0x61a},
		{0x64b, 0x65f}, {0x6d6, 0x6dc}, {0xe31, 0xe31}, {0xe34, 0xe3a},
		{0xe47, 0xe4e}, {0x1ab0, 0x1aff}, {0x1dc0, 0x1dff},
		{0x20d0, 0x20ff}, {0x3099, 0x309a}, {0xfe20, 0xfe2f},
	}, wide[] = {
		{0x1100, 0x115f}, {0x2e80, 0x303e}, {0x3041, 0x33ff},
		{0x3400, 0x4dbf}, {0x4e00, 0x9fff}, {0xa000, 0xa4cf},
		{0xac00, 0xd7a3}, {0xf900, 0xfaff}, {0xfe30, 0xfe6f},
		{0xff00, 0xff60}, {0xffe0, 0xffe6}, {0x1f300, 0x1f64f},
		{0x1f680, 0x1f6ff}, {0x1f900, 0x1f9ff}, {0x20000, 0x3fffd},
	};
	if (c < 0x300) {
		return 1;
	}
	for (size_t i = 0; i < sizeof(zero) / sizeof(*zero); i++) {
		if (c >= zero[i].from && c <= zero[i].to) {
			return 0;
		}
	}
	for (size_t i = 0; i < sizeof(wide) / sizeof(*wide); i++) {
		if (c >= wide[i].from && c <= wide[i].to) {
			return 2;
		}
	}
	return 1;
}

int text_wrap(const uint32_t *cp, size_t n, int cols, struct span *out,
		int max, bool *more) {
	int rows = 0;
	size_t i = 0;
	cols = cols < 2 ? 2 : cols;
	*more = false;
	do {
		if (rows == max) {
			*more = true;
			return rows;
		}
		size_t start = i, space = 0;
		int w = 0, space_w = 0;
		while (i < n && cp[i] != '\n' && w + text_width(cp[i]) <= cols) {
			if (cp[i] == ' ') {
				space = i;
				space_w = w;
			}
			w += text_width(cp[i++]);
		}
		out[rows++] = (struct span){start, i - start};
		if (i < n && cp[i] == '\n') {
			i++;
		} else if (i < n) {
			/* A word is moved down as a whole if that wastes little. */
			if (cp[i] != ' ' && space > start && space_w >= cols * 2 / 3) {
				out[rows - 1].len = space - start;
				i = space;
			}
			while (i < n && cp[i] == ' ') {
				i++;
			}
			i += i < n && cp[i] == '\n';
		}
	} while (i < n);
	return rows;
}

static int put(uint32_t *row, int cols, int x, const uint32_t *cp, size_t n,
		int colour) {
	for (size_t i = 0; i < n; i++) {
		int w = text_width(cp[i]);
		if (w == 0 || x + w > cols) {
			continue;
		}
		row[x++] = CELL(cp[i], colour);
		if (w == 2) {
			row[x++] = CELL(CELL_TAIL, colour);
		}
	}
	return x;
}

static void blank(uint32_t *row, int cols) {
	for (int i = 0; i < cols; i++) {
		row[i] = CELL(' ', COL_INFO);
	}
}

int text_entry(const char *time, const char *source, const char *msg,
		size_t msg_len, int priority, int cols, uint32_t *rows, int max) {
	uint32_t text[TEXT_MAX], head[64];
	struct span span[64];
	max = max > 64 ? 64 : max;
	/* time 8, space, source up to 14, space; no head on a tiny screen */
	int name = cols >= 80 ? 14 : 8, left = cols >= 40 ? 9 + name + 1 : 0;
	int colour = priority <= 3 ? COL_ERROR : priority == 4 ? COL_WARNING :
		priority == 5 ? COL_NOTICE : priority == 6 ? COL_INFO : COL_DEBUG;
	size_t n = text_clean(msg, msg_len, text, TEXT_MAX);
	bool more;
	int count = text_wrap(text, n, cols - left, span, max, &more);
	for (int r = 0; r < count; r++) {
		uint32_t *row = rows + (size_t)r * cols;
		blank(row, cols);
		int x = put(row, cols, left, text + span[r].start, span[r].len, colour);
		if (more && r == count - 1) {
			x = x > cols - 4 ? cols - 4 : x;
			if (x >= 0) {
				put(row, cols, x, (const uint32_t[]){' ', '.', '.', '.'}, 4,
					COL_MARK);
			}
		}
	}
	if (left) {
		n = text_clean(time, strlen(time), head, 8);
		put(rows, 8, 0, head, n, COL_TIME);
		n = text_clean(source, strlen(source), head, 64);
		put(rows, 9 + name, 9, head, n, COL_SOURCE);
	}
	return count;
}

void text_mark(const char *msg, int cols, uint32_t *row) {
	uint32_t cp[256];
	size_t n = text_clean(msg, strlen(msg), cp, 256);
	blank(row, cols);
	put(row, cols, 0, cp, n, COL_MARK);
}
