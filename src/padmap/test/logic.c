/* Mapping logic, without devices. Argument: the directory of the profiles. */
#include "padmap.h"
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { fails++; \
	fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x); } } while (0)

static char seen[4096];
static int kbd_down[KEY_CNT];
static void kbd(void *d, int code, int down) {
	(void)d;
	size_t n = strlen(seen);
	snprintf(seen + n, sizeof seen - n, "%s%s ", down ? "+" : "-", key_name(code));
	kbd_down[code] += down ? 1 : -1;
}
static struct profile P;
static struct engine E;
static struct pad pad;
static int64_t T = 1000;

static void start(const char *id, const char *sys) {
	CHECK(profile_load(&P, id, sys));
	engine_init(&E, &P, kbd, NULL);
	*seen = 0;
	engine_update(&E, T, &pad);
}
static void key(int code, bool down) {
	engine_key(&E, code, down);
	engine_update(&E, ++T, &pad);
}
static void tap(int code) { key(code, true); key(code, false); }
static bool centred(void) {
	return !pad.buttons && !pad.lx && !pad.ly && !pad.rx && !pad.ry && !pad.lt && !pad.rt &&
		!pad.hx && !pad.hy;
}

static void users_keys(void) {
	/* The user's words: W A S D, Left Shift nitrous, Space handbrake, gears Up/Down. */
	const char *ids[] = {"racing", "nfs-mw"};
	for (int i = 0; i < 2; i++) {
		start(ids[i], "windows");
		key(KEY_W, true); CHECK(pad.rt == 255 && !pad.lt); key(KEY_W, false); CHECK(!pad.rt);
		key(KEY_S, true); CHECK(pad.lt == 255); key(KEY_S, false);
		key(KEY_A, true); CHECK(pad.lx == -32767); key(KEY_A, false);
		key(KEY_D, true); CHECK(pad.lx == 32767); key(KEY_D, false);
		key(KEY_LEFTSHIFT, true); CHECK(pad.buttons == PAD_BTN(C_B)); key(KEY_LEFTSHIFT, false);
		key(KEY_SPACE, true); CHECK(pad.buttons == PAD_BTN(C_A)); key(KEY_SPACE, false);
		CHECK(centred());
		key(KEY_UP, true);
		CHECK(i ? pad.ry == -32767 && !pad.hy : pad.hy == -1 && !pad.ry);
		key(KEY_UP, false);
		key(KEY_DOWN, true);
		CHECK(i ? pad.ry == 32767 : pad.hy == 1);
		key(KEY_DOWN, false);
		CHECK(!*seen);
	}
	start("nfs-mw", "ps2");
	key(KEY_W, true); CHECK(pad.buttons == PAD_BTN(C_A));
	key(KEY_LEFTSHIFT, true); CHECK(pad.buttons == (PAD_BTN(C_A) | PAD_BTN(C_LB)));
	key(KEY_UP, true); CHECK(pad.rt == 255);
	key(KEY_DOWN, true); CHECK(pad.lt == 255);
	key(KEY_SPACE, true); CHECK(pad.buttons & PAD_BTN(C_RB));
	start("nfs-mw", "gc");
	key(KEY_LEFTSHIFT, true); CHECK(pad.buttons == PAD_BTN(C_X));
	key(KEY_LEFTSHIFT, false); key(KEY_UP, true); CHECK(pad.buttons == PAD_BTN(C_Y));
	start("nfs-mw", "ps3");
	key(KEY_LEFTSHIFT, true); CHECK(pad.buttons == PAD_BTN(C_A));
	key(KEY_SPACE, true); CHECK(pad.buttons == (PAD_BTN(C_A) | PAD_BTN(C_X)));
}

static void opposite(void) {
	start("racing", NULL);
	key(KEY_A, true); key(KEY_D, true); CHECK(pad.lx == 32767);
	key(KEY_D, false); CHECK(pad.lx == -32767);
	key(KEY_D, true); key(KEY_A, false); CHECK(pad.lx == 32767);
	key(KEY_D, false); CHECK(centred());
	P.opposite = OPP_NEUTRAL;
	key(KEY_A, true); key(KEY_D, true); CHECK(pad.lx == 0);
	key(KEY_A, false); CHECK(pad.lx == 32767); key(KEY_D, false);
	P.opposite = OPP_FIRST;
	key(KEY_A, true); key(KEY_D, true); CHECK(pad.lx == -32767);
	key(KEY_A, false); CHECK(pad.lx == 32767); key(KEY_D, false);
}

static void ramp(void) {
	start("racing", NULL);
	P.attack_ms = 100; P.release_ms = 50; P.max_percent = 80;
	engine_key(&E, KEY_D, true);
	int prev = 0, steps = 0;
	while (engine_update(&E, T += 5, &pad) && steps++ < 1000) {
		CHECK(pad.lx > prev);
		prev = pad.lx;
	}
	CHECK(steps >= 14 && steps <= 18); /* 80 % at 5 ms of 100 ms */
	CHECK(abs(pad.lx - 26213) <= 2);
	/* across to the other side: back to the centre first, no jump */
	engine_key(&E, KEY_A, true);
	engine_update(&E, T += 5, &pad); CHECK(pad.lx > 15000);
	for (steps = 0; engine_update(&E, T += 5, &pad) && steps < 1000; steps++);
	CHECK(abs(pad.lx + 26213) <= 2 && steps < 40);
	engine_key(&E, KEY_A, false); engine_key(&E, KEY_D, false);
	for (steps = 0; engine_update(&E, T += 5, &pad) && steps < 1000; steps++);
	CHECK(centred() && steps < 12);
	P.release_ms = 0;
	engine_key(&E, KEY_D, true);
	while (engine_update(&E, T += 5, &pad));
	engine_key(&E, KEY_D, false);
	CHECK(!engine_update(&E, T += 5, &pad) && centred());
}

static void passing(void) {
	start("racing", NULL);
	tap(KEY_T); CHECK(!strcmp(seen, "+T -T ")); *seen = 0;
	const int always[] = {KEY_LEFTMETA, KEY_RIGHTMETA, KEY_VOLUMEUP, KEY_VOLUMEDOWN, KEY_MUTE,
		KEY_BRIGHTNESSUP, KEY_BRIGHTNESSDOWN, KEY_PLAYPAUSE, KEY_NEXTSONG, KEY_PREVIOUSSONG,
		KEY_STOPCD, KEY_POWER};
	for (size_t i = 0; i < sizeof always / sizeof *always; i++) {
		CHECK(key_reserved(always[i]));
		key(always[i], true); CHECK(kbd_down[always[i]] == 1);
		key(always[i], false); CHECK(kbd_down[always[i]] == 0);
	}
	*seen = 0;
	key(KEY_LEFTMETA, true); tap(KEY_W); CHECK(centred()); key(KEY_LEFTMETA, false);
	CHECK(!strcmp(seen, "+LEFTMETA +W -W -LEFTMETA "));

	/* Every one of these keys drives the pad, and still the chords get through. */
	int a = action_find("speedbreaker");
	P.act[a].nkeys = 4;
	memcpy(P.act[a].keys, (int[]){KEY_LEFTALT, KEY_F4, KEY_LEFTCTRL, KEY_F2}, sizeof(int[4]));
	engine_init(&E, &P, kbd, NULL); *seen = 0;
	key(KEY_LEFTALT, true); CHECK(!*seen && pad.buttons == PAD_BTN(C_X));
	tap(KEY_F4);
	key(KEY_LEFTALT, false);
	CHECK(!strcmp(seen, "+LEFTALT +F4 -F4 -LEFTALT ")); *seen = 0;
	CHECK(centred());
	key(KEY_LEFTCTRL, true); key(KEY_LEFTALT, true); tap(KEY_F2); tap(KEY_BACKSPACE);
	for (int f = KEY_F1; f <= KEY_F12; f = f == KEY_F10 ? KEY_F11 : f + 1) {
		key(f, true); CHECK(kbd_down[f] == 1); key(f, false);
	}
	CHECK(strstr(seen, "+F2 -F2 +BACKSPACE -BACKSPACE"));
	key(KEY_LEFTALT, false); key(KEY_LEFTCTRL, false);
	for (int c = 0; c < KEY_CNT; c++) CHECK(!kbd_down[c]);
	tap(KEY_F4); CHECK(!strstr(seen, "+F4 -F4 +F4")); /* alone it is the pad's again */

	CHECK(!E.emergency); *seen = 0;
	key(KEY_RIGHTCTRL, true); key(KEY_LEFTALT, true); tap(KEY_ESC);
	CHECK(E.emergency && !strstr(seen, "ESC"));
	engine_release_all(&E);
	for (int c = 0; c < KEY_CNT; c++) CHECK(!kbd_down[c]);
}

static void no_sticking(void) {
	start("nfs-mw", NULL);
	/* released while everything is held, as in pause */
	const int k[] = {KEY_W, KEY_A, KEY_LEFTSHIFT, KEY_T, KEY_LEFTCTRL, KEY_UP};
	for (int i = 0; i < 6; i++) key(k[i], true);
	CHECK(!centred() && kbd_down[KEY_T] == 1);
	engine_release_all(&E);
	engine_update(&E, ++T, &pad);
	CHECK(centred() && !kbd_down[KEY_T] && !kbd_down[KEY_LEFTCTRL]);
	for (int i = 0; i < 6; i++) key(k[i], false); /* late releases do nothing */
	CHECK(centred() && !kbd_down[KEY_T] && !kbd_down[KEY_LEFTCTRL]);
	/* two keyboards holding one key */
	key(KEY_W, true); key(KEY_W, true); key(KEY_W, false); CHECK(pad.rt == 255);
	key(KEY_W, false); CHECK(!pad.rt);
	/* two keys for one control */
	key(KEY_KP8, true); key(KEY_I, true); key(KEY_I, false); CHECK(pad.hy == -1);
	key(KEY_KP8, false); CHECK(centred());
	/* Super pressed after W: W's release still goes where its press went */
	*seen = 0;
	key(KEY_W, true); key(KEY_LEFTMETA, true); key(KEY_W, false); key(KEY_LEFTMETA, false);
	CHECK(!strcmp(seen, "+LEFTMETA -LEFTMETA ") && centred());
	/* and random typing always ends at rest */
	unsigned s = 1;
	bool down[KEY_CNT] = {0};
	for (int i = 0; i < 200000; i++) {
		s = s * 1103515245 + 12345;
		int c = 1 + (s >> 16) % 250;
		down[c] = !down[c];
		key(c, down[c]);
		if (i % 5000 == 0) {
			engine_release_all(&E);
			memset(down, 0, sizeof down);
		}
		if (strlen(seen) > 3000) *seen = 0;
	}
	for (int c = 1; c < KEY_CNT; c++) if (down[c]) key(c, false);
	CHECK(centred());
	for (int c = 0; c < KEY_CNT; c++) CHECK(!kbd_down[c]);
}

static void key_output(void) {
	start("nfs-mw-keys", "windows");
	key(KEY_W, true); key(KEY_LEFTSHIFT, true); key(KEY_UP, true);
	CHECK(!strcmp(seen, "+UP +LEFTALT +LEFTSHIFT ") && centred());
	engine_release_all(&E);
	CHECK(!kbd_down[KEY_UP] && !kbd_down[KEY_LEFTALT] && !kbd_down[KEY_LEFTSHIFT]);
	*seen = 0;
	engine_update(&E, ++T, &pad);
	CHECK(!*seen);
}

static void matching(const char *dir) {
	char path[4000];
	struct ini rules = {0}, assign = {0};
	snprintf(path, sizeof path, "%s/match.conf", dir);
	CHECK(ini_load(&rules, path));
	ini_set(&assign, "games", "ps2-1", "gamepad");
#define M(id, sys, serial, title) match_profile(&assign, &rules, id, sys, serial, title)
	CHECK(!strcmp(M("a", "windows", "", "Need for Speed - Most Wanted"), "nfs-mw"));
	CHECK(!strcmp(M("a", "windows", "", "NFS: Most Wanted (Black Edition)"), "nfs-mw"));
	CHECK(!strcmp(M("a", "windows", "", "Need For Speed Most Wanted 2012"), "nfs-mw-2012"));
	CHECK(!strcmp(M("a", "ps3", "", "Need for Speed\xe2\x84\xa2 Most Wanted"), "nfs-mw"));
	CHECK(!strcmp(M("a", "ps3", "", "NEED FOR SPEED\xc2\xae: Most Wanted"), "nfs-mw"));
	CHECK(!strcmp(M("a", "ps2", "SLUS-21267", "game"), "nfs-mw"));
	CHECK(!strcmp(M("ps2-1", "ps2", "SLUS-21267", "game"), "gamepad"));
	CHECK(!strcmp(M("a", "gc", "", "Need for Speed Carbon"), "racing"));
	CHECK(!strcmp(M("a", "ps2", "", "Burnout 3: Takedown"), "racing"));
	CHECK(!strcmp(M("a", "ps1", "", "Final Fantasy VII"), "gamepad"));
	CHECK(!strcmp(M("a", "windows", "", "Portal 2"), "none"));
	CHECK(!strcmp(M("a", "windows", "", "The Embrace"), "none")); /* whole words only */
}

int main(int argc, char **argv) {
	if (argc != 2)
		return 2;
	setenv("ZRN_PADMAP_DATA", argv[1], 1);
	setenv("XDG_CONFIG_HOME", "/nonexistent", 1);
	CHECK(key_parse("w") == KEY_W && key_parse("KEY_UP") == KEY_UP && key_parse("BTN_A") < 0);
	CHECK(key_parse("no such key") < 0 && key_parse("") < 0);
	users_keys();
	opposite();
	ramp();
	passing();
	no_sticking();
	key_output();
	matching(argv[1]);
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
