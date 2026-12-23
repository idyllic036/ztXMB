/* Unit test for outpolicy.c: no backend, no display. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../outpolicy.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; \
	printf("FAIL %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)

static char trace[256];
static const struct out_dev *cur;
static const char *broken = "";

static bool enable(void *ctx, int i) {
	bool ok = !strstr(broken, cur[i].name);
	sprintf(trace + strlen(trace), "%s%s ", ok ? "+" : "!", cur[i].name);
	return ok;
}
static void disable(void *ctx, int i) {
	sprintf(trace + strlen(trace), "-%s ", cur[i].name);
}
static const struct out_ops ops = {enable, disable};

static const char *plan(struct out_dev *d, int n, bool *ok) {
	trace[0] = 0;
	cur = d;
	*ok = out_plan(d, n, &ops, NULL);
	return trace;
}

static void test_outputs(void) {
	bool ok;
	struct out_dev in = {"eDP-1"}, tv = {"HDMI-A-1"}, dp = {"DP-1"};

	struct out_dev a[] = {in};
	CHECK(!strcmp(plan(a, 1, &ok), "+eDP-1 ") && ok);

	/* At start with a TV the panel is never touched. */
	struct out_dev b[] = {in, tv};
	CHECK(!strcmp(plan(b, 2, &ok), "+HDMI-A-1 ") && ok && !b[0].enabled);

	/* Unplug: only the panel is left. Replug: TV first, then panel off. */
	struct out_dev c[] = {b[0]};
	CHECK(!strcmp(plan(c, 1, &ok), "+eDP-1 ") && ok);
	struct out_dev d[] = {c[0], tv};
	CHECK(!strcmp(plan(d, 2, &ok), "+HDMI-A-1 -eDP-1 ") && ok);
	CHECK(!strcmp(plan(d, 2, &ok), "") && ok); /* stable */

	struct out_dev e[] = {dp, in, tv};
	CHECK(!strcmp(plan(e, 3, &ok), "+DP-1 +HDMI-A-1 ") && ok);
	struct out_dev e1[] = {e[1], e[2]}; /* one of the two goes */
	CHECK(!strcmp(plan(e1, 2, &ok), "") && ok && e1[1].enabled);

	/* For the virtual machine, where no connector is called eDP. */
	CHECK(out_rank("Virtual-2") == RANK_EXTERNAL);
	out_set_internal("Virtual-2");
	CHECK(out_rank("Virtual-2") == RANK_INTERNAL);
	CHECK(out_rank("Virtual-1") == RANK_EXTERNAL);
	CHECK(out_rank("eDP-1") == RANK_INTERNAL);
	out_set_internal(NULL);
	CHECK(out_rank("Virtual-2") == RANK_EXTERNAL);

	broken = "HDMI-A-1";
	struct out_dev f[] = {tv, in};
	CHECK(!strcmp(plan(f, 2, &ok), "!HDMI-A-1 +eDP-1 ") && ok);
	CHECK(f[0].failed && f[1].enabled);
	/* The panel stays on while a new, broken TV is tried. */
	struct out_dev g[] = {{"eDP-1", .enabled = true}, tv};
	CHECK(!strcmp(plan(g, 2, &ok), "!HDMI-A-1 ") && ok && g[0].enabled);
	struct out_dev h[] = {tv, dp, in}; /* the other external one works */
	CHECK(!strcmp(plan(h, 3, &ok), "!HDMI-A-1 +DP-1 ") && ok);
	broken = "HDMI-A-1 eDP-1";
	struct out_dev i[] = {tv, in};
	plan(i, 2, &ok);
	CHECK(!ok);
	broken = "";

	CHECK(out_rank("LVDS-1") == RANK_INTERNAL && out_rank("DSI-1") == RANK_INTERNAL);
	struct out_dev j[] = {{"Unknown-1"}, {"LVDS-1"}};
	CHECK(!strcmp(plan(j, 2, &ok), "+LVDS-1 ") && ok);
	CHECK(!plan(NULL, 0, &ok)[0] && !ok);
}

static bool is(struct out_try t, int w, int h, int r) {
	return t.width == w && t.height == h && t.refresh == r;
}

static void test_modes(void) {
	struct out_try t[32];
	struct out_rules r;
	out_rules_init(&r);
	const struct out_rule *tv = out_rules_find(&r, "Panasonic Industry Company",
		"Panasonic-TV", "HDMI-A-1");
	CHECK(tv && tv->scale == 1);
	CHECK(out_rules_find(&r, "MEI", "Panasonic-TV", "HDMI-A-1") == tv);
	CHECK(out_rules_find(&r, "MEI", "0xA296", "HDMI-A-1") == tv);
	CHECK(!out_rules_find(&r, "Chimei Innolux Corporation", "0x1521", "eDP-1"));
	CHECK(!out_rules_find(&r, "Panasonic Industry Company", NULL, "HDMI-A-1"));
	CHECK(!out_rules_find(&r, NULL, NULL, "HEADLESS-1"));
	if (!tv) {
		return;
	}

	struct out_mode panel[] = {{1920, 1080, 60000}, {1920, 1080, 144000, true}};
	int n = out_candidates(NULL, panel, 2, t);
	CHECK(n == 2 && is(t[0], 1920, 1080, 144000) && is(t[1], 1920, 1080, 60000));

	struct out_mode full[] = {{1280, 720, 50000, true}, {1920, 1080, 60000},
		{1280, 720, 60000}, {1366, 768, 50000}, {1366, 768, 59790}};
	n = out_candidates(tv, full, 5, t);
	CHECK(n == 5 && is(t[0], 1366, 768, 59790) && is(t[1], 1366, 768, 50000));
	CHECK(is(t[2], 1280, 720, 60000) && is(t[3], 1280, 720, 50000));
	CHECK(is(t[4], 1920, 1080, 60000));

	struct out_mode rounded[] = {{1280, 720, 50000, true}, {1360, 768, 60015},
		{1368, 768, 59882}, {1280, 720, 60000}};
	n = out_candidates(tv, rounded, 4, t);
	CHECK(n == 4 && is(t[0], 1368, 768, 59882) && is(t[1], 1360, 768, 60015));
	CHECK(is(t[2], 1280, 720, 60000));

	/* No 1366 mode: custom, 720p60, preferred, rest. */
	struct out_mode none[] = {{1280, 720, 50000, true}, {1920, 1080, 60000},
		{1280, 720, 60000}};
	n = out_candidates(tv, none, 3, t);
	CHECK(n == 4 && t[0].index == OUT_CUSTOM && is(t[0], 1366, 768, 59790));
	CHECK(t[1].index == 2 && t[2].index == 0 && t[3].index == 1);

	n = out_candidates(NULL, NULL, 0, t);
	CHECK(n == 1 && t[0].index == OUT_DEFAULT);
	n = out_candidates(tv, NULL, 0, t);
	CHECK(n == 2 && t[0].index == OUT_CUSTOM && t[1].index == OUT_DEFAULT);

	/* User entries win over built-in ones. */
	CHECK(out_rules_add(&r, "make=Panasonic mode=1920x1080 scale=1.5"));
	const struct out_rule *u = out_rules_find(&r, "Panasonic Industry Company",
		"Panasonic-TV", "HDMI-A-1");
	CHECK(u && u->mode.width == 1920 && u->mode.refresh == 0 && u->scale == 1.5f);
	n = out_candidates(u, full, 5, t);
	CHECK(is(t[0], 1920, 1080, 60000));
	CHECK(!out_rules_add(&r, "make=X mode=big"));
	CHECK(!out_rules_add(&r, "make=\"X mode=1x1"));
	CHECK(!out_rules_add(&r, "colour=red"));
	out_rules_free(&r);
}

int main(void) {
	test_outputs();
	test_modes();
	printf("outpolicy: %s\n", failures ? "FAILED" : "all checks passed");
	return failures != 0;
}
