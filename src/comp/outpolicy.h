/*
 * Which displays to use and in which mode. Plain functions on plain data, so
 * that test/outpolicy_test.c can check them without a backend.
 */
#ifndef ZRN_XMB_COMP_OUTPOLICY_H
#define ZRN_XMB_COMP_OUTPOLICY_H

#include <stdbool.h>

enum out_rank { RANK_UNKNOWN, RANK_INTERNAL, RANK_EXTERNAL };

struct out_mode {
	int width, height;
	int refresh; /* mHz, 0 = any */
	bool preferred;
};

/* A mode table entry. Patterns are case-insensitive substrings, alternatives
 * separated by '|'; an empty pattern matches everything. */
struct out_rule {
	char make[128], model[128], name[64];
	struct out_mode mode, fallback; /* width 0 = not given */
	float scale;                    /* 0 = not given */
};

struct out_rules {
	struct out_rule *v;
	int n;
};

/* One way to light up an output. */
struct out_try {
	int index; /* into the output's modes, or OUT_CUSTOM or OUT_DEFAULT */
	int width, height, refresh;
};
#define OUT_CUSTOM (-1)
#define OUT_DEFAULT (-2) /* enable without setting a mode */

struct out_dev {
	const char *name;
	bool enabled; /* in: current state, out: new state */
	bool failed;  /* no mode could be set */
};

struct out_ops {
	bool (*enable)(void *ctx, int i);
	void (*disable)(void *ctx, int i);
};

enum out_rank out_rank(const char *connector);
/* For tests: treat this connector as internal, too. NULL: none. */
void out_set_internal(const char *connector);

void out_rules_init(struct out_rules *r); /* built-in entries */
bool out_rules_load(struct out_rules *r, const char *path);
bool out_rules_add(struct out_rules *r, const char *line);
void out_rules_free(struct out_rules *r);
/* Newest entry wins. NULL strings are fine. */
const struct out_rule *out_rules_find(const struct out_rules *r,
	const char *make, const char *model, const char *name);

/* Fill `out` (room for n + 4) with modes in the order to try them. */
int out_candidates(const struct out_rule *rule, const struct out_mode *modes,
	int n, struct out_try *out);

/*
 * Enable the external outputs, or the internal ones if there is no working
 * external one, then disable the rest. An output is only disabled after
 * another one works. Returns false if nothing could be enabled.
 */
bool out_plan(struct out_dev *devs, int n, const struct out_ops *ops, void *ctx);

#endif
