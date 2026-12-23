#include "outpolicy.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define REFRESH_TOLERANCE 1000 /* mHz */

static const char *const builtin[] = {
	/* The panel is 1366x768. Its EDID prefers 1280x720@50 and also offers
	 * 1920x1080, which the TV would rescale. EDID: MEI 0xa296. */
	"make=\"MEI|Matsushita|Panasonic\" model=\"Panasonic-TV|0xa296\" "
		"mode=1366x768@59.79 scale=1 fallback=1280x720@60",
};

static char test_internal[64];

void out_set_internal(const char *c) {
	snprintf(test_internal, sizeof(test_internal), "%s", c ? c : "");
}

enum out_rank out_rank(const char *c) {
	if ((*test_internal && !strcmp(c, test_internal)) ||
			!strncasecmp(c, "eDP", 3) || !strncasecmp(c, "LVDS", 4) ||
			!strncasecmp(c, "DSI", 3)) {
		return RANK_INTERNAL;
	}
	/* The firmware framebuffer (simpledrm) shows up as Unknown-1. */
	return strncasecmp(c, "Unknown", 7) ? RANK_EXTERNAL : RANK_UNKNOWN;
}

/* --- mode table ------------------------------------------------------- */

static bool parse_mode(const char *v, struct out_mode *m) {
	double hz = 0;
	int n = sscanf(v, "%dx%d@%lf", &m->width, &m->height, &hz);
	m->refresh = (int)(hz * 1000 + 0.5);
	return n >= 2 && m->width > 0 && m->height > 0 && hz >= 0 && hz < 1000;
}

/* key=value or key="value with spaces", separated by blanks. */
bool out_rules_add(struct out_rules *r, const char *line) {
	struct out_rule e = {0};
	char buf[1024];
	snprintf(buf, sizeof(buf), "%s", line);
	for (char *p = buf;;) {
		p += strspn(p, " \t\r\n");
		if (!*p) {
			break;
		}
		char *key = p, *eq = strchr(p, '=');
		if (!eq) {
			return false;
		}
		*eq = '\0';
		char *val = eq + 1, *end;
		if (*val == '"') {
			end = strchr(++val, '"');
			if (!end) {
				return false;
			}
		} else {
			end = val + strcspn(val, " \t\r\n");
		}
		p = *end ? end + 1 : end;
		*end = '\0';

		if (!strcmp(key, "make")) {
			snprintf(e.make, sizeof(e.make), "%s", val);
		} else if (!strcmp(key, "model")) {
			snprintf(e.model, sizeof(e.model), "%s", val);
		} else if (!strcmp(key, "name")) {
			snprintf(e.name, sizeof(e.name), "%s", val);
		} else if (!strcmp(key, "mode")) {
			if (!parse_mode(val, &e.mode)) {
				return false;
			}
		} else if (!strcmp(key, "fallback")) {
			if (!parse_mode(val, &e.fallback)) {
				return false;
			}
		} else if (!strcmp(key, "scale")) {
			e.scale = strtof(val, NULL);
			if (!(e.scale >= 0.5f && e.scale <= 8)) {
				return false;
			}
		} else {
			return false;
		}
	}
	struct out_rule *v = realloc(r->v, (r->n + 1) * sizeof(*v));
	if (!v) {
		return false;
	}
	r->v = v;
	r->v[r->n++] = e;
	return true;
}

void out_rules_init(struct out_rules *r) {
	*r = (struct out_rules){0};
	for (size_t i = 0; i < sizeof(builtin) / sizeof(*builtin); i++) {
		out_rules_add(r, builtin[i]);
	}
}

bool out_rules_load(struct out_rules *r, const char *path) {
	FILE *f = fopen(path, "re");
	if (!f) {
		return false;
	}
	char *line = NULL;
	size_t cap = 0;
	for (int n = 1; getline(&line, &cap, f) >= 0; n++) {
		char *p = line + strspn(line, " \t\r\n");
		if (*p && *p != '#' && !out_rules_add(r, p)) {
			fprintf(stderr, "%s:%d: bad entry ignored\n", path, n);
		}
	}
	free(line);
	fclose(f);
	return true;
}

void out_rules_free(struct out_rules *r) {
	free(r->v);
	*r = (struct out_rules){0};
}

static bool matches(const char *patterns, const char *value) {
	if (!*patterns) {
		return true;
	}
	char buf[128], *save = NULL;
	snprintf(buf, sizeof(buf), "%s", patterns);
	for (char *p = strtok_r(buf, "|", &save); p; p = strtok_r(NULL, "|", &save)) {
		if (value && strcasestr(value, p)) {
			return true;
		}
	}
	return false;
}

const struct out_rule *out_rules_find(const struct out_rules *r,
		const char *make, const char *model, const char *name) {
	for (int i = r->n - 1; i >= 0; i--) {
		const struct out_rule *e = &r->v[i];
		if (matches(e->make, make) && matches(e->model, model) &&
				matches(e->name, name)) {
			return e;
		}
	}
	return NULL;
}

/* --- choosing a mode -------------------------------------------------- */

struct list {
	const struct out_mode *modes;
	int n;
	struct out_try *out;
	int len;
};

static void push(struct list *l, int i) {
	for (int k = 0; k < l->len; k++) {
		if (l->out[k].index == i) {
			return;
		}
	}
	const struct out_mode *m = &l->modes[i];
	l->out[l->len++] = (struct out_try){i, m->width, m->height, m->refresh};
}

/* Listed modes within `slack` pixels of the wanted size (same height give or
 * take 2 lines), best match first. */
static void push_matching(struct list *l, const struct out_mode *want,
		int slack, bool any_refresh) {
	for (;;) {
		int best = -1;
		long best_cost = 0;
		for (int i = 0; i < l->n; i++) {
			const struct out_mode *m = &l->modes[i];
			int dw = abs(m->width - want->width);
			int dh = abs(m->height - want->height);
			int dr = want->refresh ? abs(m->refresh - want->refresh)
				: 1000000 - m->refresh;
			if (dw > slack || dh > (slack ? 2 : 0) || (want->refresh &&
					!any_refresh && dr > REFRESH_TOLERANCE)) {
				continue;
			}
			bool seen = false;
			for (int k = 0; k < l->len; k++) {
				seen |= l->out[k].index == i;
			}
			long cost = (dw + dh) * 10000000L + dr;
			if (!seen && (best < 0 || cost < best_cost)) {
				best = i;
				best_cost = cost;
			}
		}
		if (best < 0) {
			return;
		}
		push(l, best);
	}
}

int out_candidates(const struct out_rule *rule, const struct out_mode *modes,
		int n, struct out_try *out) {
	struct list l = {modes, n, out, 0};

	if (rule && rule->mode.width) {
		push_matching(&l, &rule->mode, 0, false);
		/* Drivers round 1366 to a multiple of 8: 1360 or 1368. */
		push_matching(&l, &rule->mode, 8, false);
		if (l.len == 0) {
			out[l.len++] = (struct out_try){OUT_CUSTOM, rule->mode.width,
				rule->mode.height, rule->mode.refresh};
		}
		push_matching(&l, &rule->mode, 0, true);
	}
	if (rule && rule->fallback.width) {
		push_matching(&l, &rule->fallback, 0, false);
	}

	/* The preferred size at its highest refresh rate. */
	int pref = n > 0 ? 0 : -1;
	for (int i = 0; i < n; i++) {
		if (modes[i].preferred) {
			pref = i;
			break;
		}
	}
	if (pref >= 0) {
		struct out_mode want = modes[pref];
		if (rule && rule->mode.width) {
			push(&l, pref);
		}
		want.refresh = 0;
		push_matching(&l, &want, 0, true);
	}

	/* Anything else, largest first, then fastest. */
	while (n > 0) {
		int best = -1;
		for (int i = 0; i < n; i++) {
			bool seen = false;
			for (int k = 0; k < l.len; k++) {
				seen |= out[k].index == i;
			}
			if (seen) {
				continue;
			}
			long a = (long)modes[i].width * modes[i].height;
			long b = best < 0 ? -1 : (long)modes[best].width * modes[best].height;
			if (a > b || (a == b && modes[i].refresh > modes[best].refresh)) {
				best = i;
			}
		}
		if (best < 0) {
			break;
		}
		push(&l, best);
	}
	if (n == 0) {
		out[l.len++] = (struct out_try){.index = OUT_DEFAULT};
	}
	return l.len;
}

/* --- choosing outputs ------------------------------------------------- */

bool out_plan(struct out_dev *d, int n, const struct out_ops *ops, void *ctx) {
	for (;;) {
		int top = -1;
		for (int i = 0; i < n; i++) {
			if (!d[i].failed && (int)out_rank(d[i].name) > top) {
				top = out_rank(d[i].name);
			}
		}
		if (top < 0) {
			return false;
		}
		bool any = false;
		for (int i = 0; i < n; i++) {
			if (d[i].failed || (int)out_rank(d[i].name) != top) {
				continue;
			}
			if (!d[i].enabled) {
				d[i].enabled = ops->enable(ctx, i);
				d[i].failed = !d[i].enabled;
			}
			any |= d[i].enabled;
		}
		if (!any) {
			continue; /* all of them failed: next rank down */
		}
		for (int i = 0; i < n; i++) {
			if (d[i].enabled && (int)out_rank(d[i].name) != top) {
				ops->disable(ctx, i);
				d[i].enabled = false;
			}
		}
		return true;
	}
}
