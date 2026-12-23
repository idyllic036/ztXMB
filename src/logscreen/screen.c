#include "screen.h"

#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "text.h"

#define CACHE 512 /* glyphs, direct mapped */

static const uint32_t palette[COL_COUNT] = {
	[COL_TIME] = 0x707a86, [COL_SOURCE] = 0x5fb8d0, [COL_ERROR] = 0xff6b5e,
	[COL_WARNING] = 0xf0c050, [COL_NOTICE] = 0xffffff, [COL_INFO] = 0xc4c8cc,
	[COL_DEBUG] = 0x868c94, [COL_MARK] = 0xc08cf0,
};

/* --- font --------------------------------------------------------------- */

struct font {
	FT_Library lib;
	FT_Face face;
	int cw, ch, baseline;
	uint32_t key[CACHE];
	uint8_t *alpha; /* CACHE * (2 * cw * ch) */
};

/* Asking fontconfig can take many seconds and 50 MB when its cache is not
 * there yet, so the usual places on Arch come first. */
static bool find_font(char *path, size_t size, int *index) {
	static const char *const usual[] = {
		"/usr/share/fonts/TTF/DejaVuSansMono.ttf",
		"/usr/share/fonts/liberation/LiberationMono-Regular.ttf",
		"/usr/share/fonts/noto/NotoSansMono-Regular.ttf",
	};
	for (size_t i = 0; i < sizeof(usual) / sizeof(*usual); i++) {
		if (access(usual[i], R_OK) == 0) {
			*index = 0;
			return (size_t)snprintf(path, size, "%s", usual[i]) < size;
		}
	}
	FcPattern *want = FcNameParse((const FcChar8 *)
		"DejaVu Sans Mono,Liberation Mono,Noto Sans Mono,monospace:scalable=true");
	FcResult r;
	FcPattern *got = NULL;
	bool ok = false;
	if (want && FcConfigSubstitute(NULL, want, FcMatchPattern)) {
		FcDefaultSubstitute(want);
		got = FcFontMatch(NULL, want, &r);
	}
	FcChar8 *file;
	if (got && FcPatternGetString(got, FC_FILE, 0, &file) == FcResultMatch) {
		ok = (size_t)snprintf(path, size, "%s", (char *)file) < size;
		if (FcPatternGetInteger(got, FC_INDEX, 0, index) != FcResultMatch) {
			*index = 0;
		}
	}
	if (got) {
		FcPatternDestroy(got);
	}
	if (want) {
		FcPatternDestroy(want);
	}
	FcFini();
	return ok;
}

static void font_free(struct font *f) {
	if (f) {
		if (f->lib) {
			FT_Done_FreeType(f->lib); /* also the face */
		}
		free(f->alpha);
		free(f);
	}
}

static struct font *font_new(int cell_height) {
	struct font *f = calloc(1, sizeof(*f));
	char path[4096];
	int index = 0;
	if (!f || !find_font(path, sizeof(path), &index) ||
			FT_Init_FreeType(&f->lib) ||
			FT_New_Face(f->lib, path, index, &f->face)) {
		fprintf(stderr, "zrn-xmb-log: no usable monospace font\n");
		font_free(f);
		return NULL;
	}
	int px = cell_height;
	for (; px > 6; px--) {
		if (FT_Set_Pixel_Sizes(f->face, 0, px)) {
			continue;
		}
		FT_Size_Metrics *m = &f->face->size->metrics;
		if (((m->ascender - m->descender + 63) >> 6) <= cell_height) {
			break;
		}
	}
	FT_Size_Metrics *m = &f->face->size->metrics;
	int up = (m->ascender + 63) >> 6, down = (-m->descender + 63) >> 6;
	f->ch = cell_height;
	f->baseline = up + (cell_height - up - down) / 2;
	f->cw = FT_Load_Char(f->face, 'M', FT_LOAD_DEFAULT) ? 0 :
		(int)((f->face->glyph->advance.x + 32) >> 6);
	if (f->cw < 3 || f->cw > 4 * cell_height ||
			!(f->alpha = malloc((size_t)CACHE * 2 * f->cw * f->ch))) {
		font_free(f);
		return NULL;
	}
	return f;
}

/* Alpha of a glyph in a box of 2 * cw by ch; what sticks out is cut off. */
static const uint8_t *font_glyph(struct font *f, uint32_t cp, int width) {
	uint32_t slot = cp * 2654435761u >> 23; /* 9 bits */
	int stride = 2 * f->cw;
	uint8_t *box = f->alpha + (size_t)slot * stride * f->ch;
	if (f->key[slot] == cp) {
		return box;
	}
	f->key[slot] = cp;
	memset(box, 0, (size_t)stride * f->ch);
	FT_GlyphSlot g = f->face->glyph;
	unsigned id = FT_Get_Char_Index(f->face, cp);
	if (!id || FT_Load_Glyph(f->face, id, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT) ||
			(g->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY &&
			g->bitmap.pixel_mode != FT_PIXEL_MODE_MONO)) {
		/* Not in this font: an outlined box. */
		int w = width * f->cw - 2, top = f->ch / 5, bottom = f->ch - f->ch / 5;
		for (int y = top; y < bottom; y++) {
			for (int x = 1; x < w; x++) {
				if (y == top || y == bottom - 1 || x == 1 || x == w - 1) {
					box[y * stride + x] = 160;
				}
			}
		}
		return box;
	}
	for (int y = 0; y < (int)g->bitmap.rows; y++) {
		int dy = f->baseline - g->bitmap_top + y;
		if (dy < 0 || dy >= f->ch) {
			continue;
		}
		const uint8_t *src = g->bitmap.buffer + (long)y * g->bitmap.pitch;
		for (int x = 0; x < (int)g->bitmap.width; x++) {
			int dx = g->bitmap_left + x;
			if (dx >= 0 && dx < width * f->cw) {
				box[dy * stride + dx] = g->bitmap.pixel_mode ==
					FT_PIXEL_MODE_GRAY ? src[x] :
					(src[x / 8] >> (7 - x % 8) & 1) * 255;
			}
		}
	}
	return box;
}

/* --- grid --------------------------------------------------------------- */

bool screen_init(struct screen *s, int width, int height) {
	*s = (struct screen){.width = width, .height = height};
	if (width < 160 || height < 100 || width > 16384 || height > 16384) {
		return false;
	}
	int ch = (height * 32 + 540) / 1080;
	s->font = font_new(ch < 16 ? 16 : ch);
	if (!s->font) {
		return false;
	}
	s->cw = s->font->cw;
	s->ch = s->font->ch;
	s->cols = width / s->cw;
	s->rows = height / s->ch;
	s->x0 = (width - s->cols * s->cw) / 2;
	s->y0 = (height - s->rows * s->ch) / 2;
	size_t cells = (size_t)s->cols * s->rows;
	s->want = malloc(cells * sizeof(uint32_t));
	s->shown = malloc(cells * sizeof(uint32_t));
	s->strip = malloc((size_t)s->cols * s->cw * s->ch * sizeof(uint32_t));
	if (!s->want || !s->shown || !s->strip || s->cols < 8 || s->rows < 2) {
		screen_finish(s);
		return false;
	}
	screen_clear(s);
	screen_forget(s);
	return true;
}

void screen_finish(struct screen *s) {
	font_free(s->font);
	free(s->want);
	free(s->shown);
	free(s->strip);
	*s = (struct screen){0};
}

void screen_clear(struct screen *s) {
	for (int i = 0; i < s->cols * s->rows; i++) {
		s->want[i] = CELL(' ', COL_INFO);
	}
}

void screen_forget(struct screen *s) {
	memset(s->shown, 0xff, (size_t)s->cols * s->rows * sizeof(uint32_t));
}

void screen_add(struct screen *s, const uint32_t *row) {
	size_t line = s->cols * sizeof(uint32_t);
	memmove(s->want, s->want + s->cols, line * (s->rows - 1));
	memcpy(s->want + (size_t)s->cols * (s->rows - 1), row, line);
}

static void draw_cell(struct screen *s, int x, uint32_t cell, int width) {
	uint32_t cp = CELL_CH(cell), col = CELL_COL(cell);
	int stride = s->cols * s->cw, w = width * s->cw;
	uint32_t *dst = s->strip + x * s->cw;
	if (cp == ' ' || cp == CELL_TAIL) {
		for (int y = 0; y < s->ch; y++, dst += stride) {
			memset(dst, 0, w * sizeof(*dst));
		}
		return;
	}
	uint32_t rgb = palette[col < COL_COUNT ? col : COL_INFO];
	uint32_t r = rgb >> 16, g = rgb >> 8 & 255, b = rgb & 255;
	const uint8_t *a = font_glyph(s->font, cp, width);
	for (int y = 0; y < s->ch; y++, dst += stride, a += 2 * s->cw) {
		for (int i = 0; i < w; i++) {
			dst[i] = (r * a[i] / 255) << 16 | (g * a[i] / 255) << 8 |
				b * a[i] / 255;
		}
	}
}

int screen_draw(struct screen *s, uint8_t *pixels, int pitch,
		struct strip_rect *out) {
	int n = 0;
	if (s->shown[0] == UINT32_MAX) { /* the borders too */
		for (int y = 0; y < s->height; y++) {
			memset(pixels + (size_t)y * pitch, 0, (size_t)s->width * 4);
		}
	}
	for (int r = 0; r < s->rows; r++) {
		uint32_t *want = s->want + (size_t)r * s->cols;
		uint32_t *shown = s->shown + (size_t)r * s->cols;
		int from = 0, to = s->cols;
		while (from < to && want[from] == shown[from]) {
			from++;
		}
		if (from == to) {
			continue;
		}
		while (want[to - 1] == shown[to - 1]) {
			to--;
		}
		/* Never half of a wide character. */
		while (from > 0 && CELL_CH(want[from]) == CELL_TAIL) {
			from--;
		}
		while (to < s->cols && CELL_CH(want[to]) == CELL_TAIL) {
			to++;
		}
		for (int c = from; c < to; c++) {
			bool wide = c + 1 < s->cols && CELL_CH(want[c + 1]) == CELL_TAIL;
			draw_cell(s, c, want[c], wide ? 2 : 1);
			c += wide;
		}
		int stride = s->cols * s->cw, x = from * s->cw, w = (to - from) * s->cw;
		struct strip_rect rect = {s->x0 + x, s->y0 + r * s->ch,
			s->x0 + x + w, s->y0 + (r + 1) * s->ch};
		for (int y = 0; y < s->ch; y++) {
			memcpy(pixels + (size_t)(rect.y1 + y) * pitch + (size_t)rect.x1 * 4,
				s->strip + (size_t)y * stride + x, (size_t)w * 4);
		}
		memcpy(shown, want, s->cols * sizeof(*want));
		out[n++] = rect;
	}
	return n;
}
