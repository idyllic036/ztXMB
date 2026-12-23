/* Unit test of the plain parts of zrn-xmb-log: no DRM, no journal. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../logic.h"
#include "../text.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; \
	printf("FAIL %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)

/* Code points as text; anything outside ASCII as <hex>. */
static const char *show(const uint32_t *cp, size_t n) {
	static char out[2048];
	size_t at = 0;
	out[0] = '\0';
	for (size_t i = 0; i < n && at < sizeof(out) - 16; i++) {
		uint32_t c = CELL_CH(cp[i]);
		at += sprintf(out + at, c < 0x20 || c > 0x7e ? "<%x>" : "%c", c);
	}
	return out;
}

static bool cleans(const char *in, size_t n, const char *want) {
	uint32_t cp[TEXT_MAX];
	const char *got = show(cp, text_clean(in, n, cp, TEXT_MAX));
	if (strcmp(got, want)) {
		printf("  got  '%s'\n  want '%s'\n", got, want);
	}
	return !strcmp(got, want);
}
#define CLEAN(in, want) CHECK(cleans(in, sizeof(in) - 1, want))

static void test_clean(void) {
	CLEAN("plain text", "plain text");
	CLEAN("", "");
	CLEAN("two\nlines\n\n", "two<a>lines");
	CLEAN("\033[1;31mred\033[0m \033[38;5;200mpink\033[K", "red pink");
	CLEAN("\033]0;title\007a\033]8;;http://x\033\\link\033]8;;\033\\", "alink");
	CLEAN("\033Pq#0\033\\x\033(By\033cz\0337w", "xyzw");
	CLEAN("\302\2333mA\302\235evil\302\234B", "AB"); /* C1 forms */
	CLEAN("cut \033[", "cut");
	CLEAN("cut \033", "cut");
	CLEAN("\033]never closed\nnext", "<a>next");
	CLEAN("\033[3\0301m", "1m"); /* CAN ends the sequence */
	CLEAN("\033\033[1mA\033]x\033[1mB", "AB");
	CLEAN("a\tb", "a       b");
	CLEAN("x\ny\tz", "x<a>y       z");
	CLEAN("10%\r20%\r100% done\r\n", "100% done");
	CLEAN("a\0b\001\010\177c", "abc");
	CLEAN("h\303\251 \320\226 \346\227\245", "h<e9> <416> <65e5>");
	CLEAN("\377\376 \303 \340\200\200 \355\240\200 \364\220\200\200",
		"<fffd><fffd> <fffd> <fffd> <fffd> <fffd>");
	CLEAN("\303", "<fffd>");
	CLEAN("\360\237\230", "<fffd>");
	CLEAN("a\342\200\256b\342\200\213c\357\273\277d\314\201", "abcd");

	uint32_t cp[8];
	CHECK(text_clean("123456789", 9, cp, 8) == 8 && cp[7] == 0x2026);
	CHECK(text_clean("12345678", 8, cp, 8) == 8 && cp[7] == '8');
	CHECK(text_clean("\t\t", 2, cp, 8) == 8);
	CHECK(text_clean("abc", 3, cp, 0) == 0);
}

static const char *wrapped(const char *in, int cols, int max, bool *more) {
	static char out[1024];
	uint32_t cp[TEXT_MAX];
	struct span s[32];
	size_t n = text_clean(in, strlen(in), cp, TEXT_MAX);
	int rows = text_wrap(cp, n, cols, s, max, more);
	out[0] = '\0';
	for (int i = 0; i < rows; i++) {
		strcat(strcat(out, show(cp + s[i].start, s[i].len)), "|");
	}
	return out;
}

static void test_wrap(void) {
	bool more;
	CHECK(!strcmp(wrapped("", 10, 9, &more), "|") && !more);
	CHECK(!strcmp(wrapped("1234567890", 10, 9, &more), "1234567890|"));
	CHECK(!strcmp(wrapped("12345678901", 10, 9, &more), "1234567890|1|"));
	CHECK(!strcmp(wrapped("1234567 abcdef", 10, 9, &more), "1234567|abcdef|"));
	/* a long word is not worth an almost empty row */
	CHECK(!strcmp(wrapped("a bcdefghijklmn", 10, 9, &more), "a bcdefghi|jklmn|"));
	CHECK(!strcmp(wrapped("1234567890 x", 10, 9, &more), "1234567890|x|"));
	CHECK(!strcmp(wrapped("1234567890   \nx", 10, 9, &more), "1234567890|x|"));
	CHECK(!strcmp(wrapped("a\n\nb", 10, 9, &more), "a||b|"));
	CHECK(!strcmp(wrapped("a\nb\nc", 10, 2, &more), "a|b|") && more);
	/* wide characters never stick out */
	CHECK(!strcmp(wrapped("a\346\227\245\346\227\245", 4, 9, &more),
		"a<65e5>|<65e5>|"));
	CHECK(!strcmp(wrapped("\346\227\245\346\227\245", 1, 9, &more),
		"<65e5>|<65e5>|"));
}

static void test_entry(void) {
	uint32_t rows[10 * 80];
	int n = text_entry("20:15:07", "a-very-long-program-name", "hello", 5, 3,
		80, rows, 10);
	CHECK(n == 1);
	CHECK(!strncmp(show(rows, 80),
		"20:15:07 a-very-long-pr hello     ", 34));
	CHECK(CELL_COL(rows[24]) == COL_ERROR && CELL_COL(rows[9]) == COL_SOURCE);
	/* continuation rows are indented, and too many are cut */
	char text[2000];
	memset(text, 'x', sizeof(text));
	n = text_entry("20:15:07", "game", text, sizeof(text), 6, 80, rows, 10);
	CHECK(n == 10);
	CHECK(!strncmp(show(rows + 80, 80), "                        xxxx", 28));
	CHECK(!strcmp(show(rows + 9 * 80 + 76, 4), " ..."));
	/* escape codes in the name do no harm either */
	n = text_entry("20:15:07", "\033[31mgame\n", "x", 1, 6, 80, rows, 10);
	CHECK(!strncmp(show(rows, 80), "20:15:07 game ", 14));
}

/* Any bytes, any width: stays inside its buffers (ASan) and prints nothing
 * but printable cells. */
static void test_hostile(void) {
	static const char *const bits[] = {"\033", "\033[", "\033]", "\007", "\r",
		"\n", "\t", "\346\227\245", "\302\233", "\033P", "\314\201", "%s%n", ";"};
	srand(1);
	for (int round = 0; round < 30000; round++) {
		char in[6000];
		size_t n = 0, want = rand() % (round % 50 ? 200 : 5900);
		while (n < want) {
			if (rand() % 3) {
				in[n++] = rand() % 2 ? rand() : ' ' + rand() % 95;
			} else {
				const char *b = bits[rand() % 13];
				memcpy(in + n, b, strlen(b));
				n += strlen(b);
			}
		}
		int cols = 8 + rand() % 200, max = 1 + rand() % 10;
		uint32_t *rows = malloc((size_t)cols * max * 4);
		int count = text_entry("20:15:07", bits[rand() % 13], in, n,
			rand() % 8, cols, rows, max);
		bool good = count >= 1 && count <= max;
		for (int i = 0; good && i < count * cols; i++) {
			uint32_t c = CELL_CH(rows[i]);
			good = (c == CELL_TAIL && i % cols &&
				text_width(CELL_CH(rows[i - 1])) == 2) ||
				(c >= 0x20 && !(c >= 0x7f && c < 0xa0) && c < 0x110000 &&
				text_width(c) > 0);
		}
		free(rows);
		if (!good) {
			CHECK(good);
			break;
		}
	}
}

static void test_conf(void) {
	struct conf c;
	conf_parse(&c, "");
	CHECK(c.enabled && !c.detailed && c.brightness == 30);
	conf_parse(&c, "enabled = false\nbrightness = 55\ndetail = detailed\n");
	CHECK(!c.enabled && c.detailed && c.brightness == 55);
	conf_parse(&c, "# brightness = 5\r\n brightness=70\r\nenabled=On\nno line");
	CHECK(c.enabled && c.brightness == 70);
	conf_parse(&c, "brightness = 0");
	CHECK(c.brightness == 1);
	conf_parse(&c, "brightness = 900\nenabled = perhaps\ndetail =\n=\n==");
	CHECK(c.brightness == 100 && c.enabled && !c.detailed);
	conf_parse(&c, "brightness = lots\n");
	CHECK(c.brightness == 30);
	conf_load(&c, "/nonexistent/file");
	CHECK(c.enabled && c.brightness == 30);
}

static void test_filter(void) {
	CHECK(log_wanted("zrn-xmb", 6, false) && !log_wanted("zrn-xmb", 7, false));
	CHECK(log_wanted("zrn-app-firefox", 7, true));
	CHECK(log_wanted("kernel", 4, false) && !log_wanted("kernel", 5, false));
	CHECK(!log_wanted("kernel", 5, true) && !log_wanted("zrn", 6, false));
	CHECK(!strcmp(log_source("zrn-app-nfsmw"), "nfsmw"));
	CHECK(!strcmp(log_source("zrn-app-"), "zrn-app-"));
	CHECK(!strcmp(log_source("zrn-power"), "zrn-power"));
}

static void test_batch(void) {
	struct batch b;
	CHECK(batch_init(&b, 2, 3));
	for (uint32_t i = 0; i < 3; i++) {
		batch_push(&b, (uint32_t[]){i, i});
	}
	CHECK(b.count == 3 && !b.dropped && batch_row(&b, 0)[0] == 0);
	for (uint32_t i = 3; i < 10; i++) {
		batch_push(&b, (uint32_t[]){i, i});
	}
	CHECK(b.count == 3 && b.dropped == 7);
	CHECK(batch_row(&b, 0)[0] == 7 && batch_row(&b, 2)[1] == 9);
	batch_clear(&b);
	batch_push(&b, (uint32_t[]){42, 42});
	CHECK(b.count == 1 && !b.dropped && batch_row(&b, 0)[0] == 42);
	batch_finish(&b);
}

static void add_light(const char *root, const char *name, const char *type,
		const char *device) {
	char p[512];
	snprintf(p, sizeof(p), "%s/class/%s", root, name);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/class/%s/type", root, name);
	FILE *f = fopen(p, "w");
	fprintf(f, "%s\n", type);
	fclose(f);
	char to[512];
	snprintf(to, sizeof(to), "%s/%s", root, device);
	snprintf(p, sizeof(p), "%s/class/%s/device", root, name);
	CHECK(symlink(to, p) == 0);
}

static void test_light(void) {
	static const char gpu[] = "/sys/devices/pci0/0000:01:00.0";
	CHECK(light_score("nvidia_0", "raw", gpu, gpu, "eDP-1"));
	CHECK(!light_score("nvidia_0", "raw", "/sys/other", gpu, "eDP-1"));
	CHECK(!light_score("ddcci3", "raw", "/sys/devices/pci0/0000:01:00.0/i2c-3/3-0037",
		gpu, "eDP-1"));
	CHECK(light_score("amdgpu_bl1", "raw", "/sys/x/drm/card1/card1-eDP-1", gpu,
		"eDP-1"));
	CHECK(!light_score("amdgpu_bl1", "raw", "/sys/x/drm/card1/card1-eDP-2", gpu,
		"eDP-1"));
	CHECK(light_score("nvidia_wmi_ec_backlight", "firmware", "", gpu, "eDP-1") >
		light_score("acpi_video0", "firmware", "", gpu, "eDP-1"));
	CHECK(!light_score("x", "raw", "", "", ""));

	char tmp[] = "/tmp/zrn-log-test.XXXXXX", root[512], p[600], name[64];
	CHECK(mkdtemp(tmp) && realpath(tmp, root));
	snprintf(p, sizeof(p), "%s/class", root);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/gpu", root);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/bus", root);
	mkdir(p, 0700);
	char class[600], dev[600];
	snprintf(class, sizeof(class), "%s/class", root);
	snprintf(dev, sizeof(dev), "%s/gpu", root);
	CHECK(!light_pick(class, dev, "eDP-1", name, sizeof(name)));
	add_light(root, "ddcci4", "raw", "bus");
	CHECK(!light_pick(class, dev, "eDP-1", name, sizeof(name)));
	add_light(root, "nvidia_0", "raw", "gpu");
	CHECK(light_pick(class, dev, "eDP-1", name, sizeof(name)) &&
		!strcmp(name, "nvidia_0"));
	add_light(root, "nvidia_wmi_ec_backlight", "firmware", "bus");
	CHECK(light_pick(class, dev, "eDP-1", name, sizeof(name)) &&
		!strcmp(name, "nvidia_wmi_ec_backlight"));
	char cmd[600];
	snprintf(cmd, sizeof(cmd), "rm -r '%s'", root);
	CHECK(system(cmd) == 0);

	CHECK(light_raw(30, 100) == 30 && light_raw(100, 255) == 255);
	CHECK(light_raw(1, 15) == 1 && light_raw(50, 96000) == 48000);
}

static void test_mode(void) {
	struct mode tuf[] = {{1920, 1080, 144028, true}, {1920, 1080, 60012},
		{1920, 1080, 40000}, {1280, 720, 60000}};
	CHECK(mode_pick(tuf, 4) == 1);
	CHECK(mode_pick(tuf, 1) == 0);
	struct mode odd[] = {{800, 600, 60000}, {1920, 1080, 60000, false, true},
		{1920, 1080, 50000}};
	CHECK(mode_pick(odd, 3) == 2);
	struct mode slow[] = {{1920, 1080, 30000, true}};
	CHECK(mode_pick(slow, 1) == 0 && mode_pick(slow, 0) == -1);
}

int main(void) {
	test_clean();
	test_wrap();
	test_entry();
	test_hostile();
	test_conf();
	test_filter();
	test_batch();
	test_light();
	test_mode();
	printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures != 0;
}
