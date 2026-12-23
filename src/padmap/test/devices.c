/* The real thing, with devices: devices PADMAP PROFILES [--vm]
 *
 * A virtual keyboard made here stands in for the user's. It is never typed on
 * unless somebody has it grabbed, zrn-padmap or this test, and what zrn-padmap
 * makes is grabbed here first; so nothing reaches a desktop that happens to
 * run on the same machine. If any of that fails: skip (77), nothing typed.
 * --vm adds tests that press keys nobody has grabbed. Only for a machine
 * without a desktop. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libevdev/libevdev-uinput.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int fails, checks;
#define CHECK(x) do { checks++; if (!(x)) { fails++; \
	fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x); } } while (0)
static const char *tool;
static char dir[] = "/tmp/zrn-padmap-test.XXXXXX", src_node[64];
static struct libevdev_uinput *src;
static int src_fd = -1, pad = -1, kbd = -1, mouse = -1;
static pid_t run;

static void end(int code) {
	if (run > 0) {
		kill(run, SIGTERM);
		for (int i = 0; i < 100 && !waitpid(run, NULL, WNOHANG); i++) usleep(20000);
	}
	if (src) libevdev_uinput_destroy(src);
	char cmd[128];
	snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
	if (system(cmd)) {}
	exit(code);
}
static void skip(const char *why) {
	printf("SKIPPED: %s\n", why);
	end(77);
}

static struct libevdev_uinput *make_source(const char *name, bool with_mouse) {
	struct libevdev *d = libevdev_new();
	struct libevdev_uinput *u = NULL;
	libevdev_set_name(d, name);
	for (int c = KEY_ESC; c <= KEY_MICMUTE; c++) libevdev_enable_event_code(d, EV_KEY, c, NULL);
	if (with_mouse) {
		libevdev_enable_event_code(d, EV_KEY, BTN_LEFT, NULL);
		libevdev_enable_event_code(d, EV_REL, REL_X, NULL);
		libevdev_enable_event_code(d, EV_REL, REL_Y, NULL);
	}
	if (libevdev_uinput_create_from_device(d, LIBEVDEV_UINPUT_OPEN_MANAGED, &u)) u = NULL;
	libevdev_free(d);
	return u;
}

static int open_node(const char *node) {
	for (int i = 0; i < 100; i++) { /* udev sets the permissions a little later */
		int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd >= 0) return fd;
		usleep(20000);
	}
	return -1;
}

/* Node of the device with this phys, read from sysfs: opening and closing
 * every input device of a machine takes the kernel a long time. */
static bool own_node(const char *phys, char *node, size_t n) {
	DIR *d = opendir("/sys/class/input");
	struct dirent *e;
	bool found = false;
	while (d && !found && (e = readdir(d))) {
		char path[300], p[64] = "";
		if (strncmp(e->d_name, "event", 5)) continue;
		snprintf(path, sizeof path, "/sys/class/input/%.20s/device/phys", e->d_name);
		FILE *f = fopen(path, "re");
		if (!f) continue;
		if (fgets(p, sizeof p, f)) p[strcspn(p, "\n")] = 0;
		fclose(f);
		found = !strcmp(p, phys);
		if (found) snprintf(node, n, "/dev/input/%.20s", e->d_name);
	}
	if (d) closedir(d);
	return found;
}
static int find_own(const char *phys) {
	char node[64];
	for (int i = 0; i < 150; i++, usleep(20000))
		if (own_node(phys, node, sizeof node)) return open_node(node);
	return -1;
}
static bool gone(const char *phys) {
	char node[64];
	for (int i = 0; i < 100; i++, usleep(20000))
		if (!own_node(phys, node, sizeof node)) return true;
	return false;
}

/* Is somebody else holding the source? */
static bool taken(void) {
	if (!ioctl(src_fd, EVIOCGRAB, 1)) {
		ioctl(src_fd, EVIOCGRAB, 0);
		return false;
	}
	return errno == EBUSY;
}
static bool wait_taken(bool want) {
	for (int i = 0; i < 200; i++) {
		if (taken() == want) return true;
		usleep(20000);
	}
	return false;
}

static bool own, anywhere; /* we hold the source; or it does not matter (VM) */
static bool mine(bool on) {
	own = !ioctl(src_fd, EVIOCGRAB, on ? 1 : 0) && on;
	return own;
}

static void type(int code, int value) {
	if (!own && !anywhere && !taken()) {
		fprintf(stderr, "nobody holds the test keyboard any more; not typing\n");
		printf("%d checks, %d failed, then stopped\n", checks, fails);
		end(1);
	}
	libevdev_uinput_write_event(src, EV_KEY, code, value);
	libevdev_uinput_write_event(src, EV_SYN, SYN_REPORT, 0);
	usleep(15000);
}
static int axis(int code) {
	struct input_absinfo a = {0};
	ioctl(pad, EVIOCGABS(code), &a);
	return a.value;
}
static bool held(int fd, int code) {
	unsigned char b[KEY_CNT / 8 + 1] = {0};
	ioctl(fd, EVIOCGKEY(sizeof b), b);
	return b[code / 8] >> (code % 8) & 1;
}
static bool nothing_held(int fd) {
	unsigned char b[KEY_CNT / 8 + 1] = {0};
	ioctl(fd, EVIOCGKEY(sizeof b), b);
	for (size_t i = 0; i < sizeof b; i++) if (b[i]) return false;
	return true;
}
static bool pad_rests(void) {
	return nothing_held(pad) && !axis(ABS_X) && !axis(ABS_Y) && !axis(ABS_RX) && !axis(ABS_RY) &&
		!axis(ABS_Z) && !axis(ABS_RZ) && !axis(ABS_HAT0X) && !axis(ABS_HAT0Y);
}

static void start(const char *profile, const char *cmd, bool all) {
	run = fork();
	if (!run) {
		if (all) execl(tool, tool, "run", profile, "--", "sh", "-c", cmd, NULL);
		execl(tool, tool, "run", "--only-device", src_node, profile, "--", "sh", "-c", cmd, NULL);
		_exit(99);
	}
	pad = find_own("zrn-padmap/pad");
	kbd = find_own("zrn-padmap/keyboard");
	if (pad < 0 || kbd < 0) skip("no virtual devices (is /dev/uinput accessible?)");
	if (ioctl(pad, EVIOCGRAB, 1) || ioctl(kbd, EVIOCGRAB, 1)) skip("cannot keep the virtual devices to myself");
	if (!wait_taken(true)) skip("zrn-padmap did not grab the test keyboard");
}
static int finish(void) {
	int st = 0;
	for (int i = 0; i < 300; i++) {
		if (waitpid(run, &st, WNOHANG) == run) { run = 0; break; }
		usleep(20000);
	}
	CHECK(!run);
	close(pad); close(kbd);
	pad = kbd = -1;
	return st;
}
static bool ctl(const char *what, const char *expect) {
	char cmd[4200], out[256] = "";
	snprintf(cmd, sizeof cmd, "'%s' %s", tool, what);
	FILE *f = popen(cmd, "r");
	if (f && !fgets(out, sizeof out, f)) *out = 0;
	if (f) pclose(f);
	return strstr(out, expect) != NULL;
}

static void step(const char *what) {
	static time_t t0;
	if (!t0) t0 = time(NULL);
	fprintf(stderr, "%3lds %s\n", (long)(time(NULL) - t0), what);
}

int main(int argc, char **argv) {
	bool vm = argc == 4 && !strcmp(argv[3], "--vm");
	if (argc < 3) return 2;
	tool = argv[1];
	if (!mkdtemp(dir)) return 1;
	setenv("ZRN_PADMAP_DATA", argv[2], 1);
	setenv("XDG_RUNTIME_DIR", dir, 1);
	setenv("XDG_CONFIG_HOME", dir, 1);
	if (access("/dev/uinput", W_OK)) skip("no access to /dev/uinput");
	src = make_source("zrn test source keyboard", vm);
	if (!src) skip("cannot create a test keyboard");
	snprintf(src_node, sizeof src_node, "%s", libevdev_uinput_get_devnode(src));
	src_fd = open_node(src_node);
	if (src_fd < 0) skip("cannot read the test keyboard");
	if (taken()) skip("somebody else grabbed the test keyboard");

	step("driving");
	/* ---- normal driving ---- */
	start("nfs-mw", "while [ ! -e $XDG_RUNTIME_DIR/stop ]; do sleep 0.05; done; exit 5", false);
	struct input_id id = {0};
	char name[64] = "";
	ioctl(pad, EVIOCGID, &id);
	ioctl(pad, EVIOCGNAME(sizeof name - 1), name);
	CHECK(id.vendor == 0x045e && id.product == 0x028e && !strcmp(name, "Microsoft X-Box 360 pad"));
	CHECK(pad_rests());
	type(KEY_W, 1); CHECK(axis(ABS_RZ) == 255 && !held(kbd, KEY_W));
	type(KEY_A, 1); CHECK(axis(ABS_X) == -32767);
	type(KEY_D, 1); CHECK(axis(ABS_X) == 32767);
	type(KEY_LEFTSHIFT, 1); CHECK(held(pad, BTN_B) && !held(kbd, KEY_LEFTSHIFT));
	type(KEY_SPACE, 1); CHECK(held(pad, BTN_A));
	type(KEY_UP, 1); CHECK(axis(ABS_RY) == -32767);
	type(KEY_T, 1); CHECK(held(kbd, KEY_T));
	struct stat st;
	char sock[200];
	snprintf(sock, sizeof sock, "%s/zrn-padmap.sock", dir);
	CHECK(!stat(sock, &st) && S_ISSOCK(st.st_mode) && (st.st_mode & 0777) == 0600);
	CHECK(ctl("status", "\"paused\":false"));

	step("pause and resume");
	/* ---- pause with everything held ---- */
	CHECK(ctl("pause", "\"paused\":true"));
	CHECK(pad_rests() && nothing_held(kbd));
	if (!mine(true)) { /* ours now: typing stays inside the test */
		CHECK(!"the keyboard was given back");
	} else {
		type(KEY_S, 1); type(KEY_S, 0); CHECK(pad_rests() && nothing_held(kbd));
		type(KEY_W, 0); type(KEY_A, 0); type(KEY_LEFTSHIFT, 0); type(KEY_UP, 0);
		/* D, Space and T stay down across resume; with read access only,
		 * zrn-padmap would wait for them, so let them go here */
		if (access(src_node, W_OK)) {
			fprintf(stderr, "     no write access to keyboards here: held-key part left out\n");
			type(KEY_D, 0); type(KEY_SPACE, 0); type(KEY_T, 0);
		}
		mine(false);
		CHECK(ctl("resume", "\"paused\":false"));
		CHECK(taken());
		CHECK(pad_rests() && nothing_held(kbd));
		CHECK(nothing_held(src_fd)); /* the desktop was told that they are up */
		if (taken()) {
			type(KEY_D, 0); type(KEY_SPACE, 0); type(KEY_T, 0);
			CHECK(pad_rests() && nothing_held(kbd));
			type(KEY_S, 1); CHECK(axis(ABS_Z) == 255); type(KEY_S, 0);
			type(KEY_LEFTMETA, 1); CHECK(held(kbd, KEY_LEFTMETA));
			type(KEY_LEFTMETA, 0); CHECK(nothing_held(kbd));
			/* ---- the emergency chord ---- */
			type(KEY_LEFTCTRL, 1); type(KEY_LEFTALT, 1); type(KEY_ESC, 1);
			CHECK(wait_taken(false) && nothing_held(kbd) && pad_rests());
		}
	}
	step("end of the game");
	/* ---- the game ends by itself ---- */
	char stop[200];
	snprintf(stop, sizeof stop, "%s/stop", dir);
	fclose(fopen(stop, "w"));
	int r = finish();
	CHECK(WIFEXITED(r) && WEXITSTATUS(r) == 5);
	CHECK(wait_taken(false) && access(sock, F_OK) && gone("zrn-padmap/pad"));
	unlink(stop);
	/* Nobody may type now, so let go of the held chord under our own grab. */
	if (mine(true)) {
		type(KEY_ESC, 0); type(KEY_LEFTALT, 0); type(KEY_LEFTCTRL, 0);
		mine(false);
	}

	step("SIGTERM");
	/* ---- SIGTERM: keyboard back at once, the game is told ---- */
	start("racing", "trap 'touch $XDG_RUNTIME_DIR/told; exit 0' TERM; while :; do sleep 0.05; done", false);
	type(KEY_W, 1);
	kill(run, SIGTERM);
	CHECK(wait_taken(false));
	finish();
	char told[200];
	snprintf(told, sizeof told, "%s/told", dir);
	CHECK(!access(told, F_OK));

	step("SIGKILL");
	/* ---- killed hard: the kernel cleans up ---- */
	if (mine(true)) { type(KEY_W, 0); mine(false); }
	start("racing", "exec sleep 4", false);
	type(KEY_W, 1); type(KEY_T, 1);
	kill(run, SIGKILL);
	CHECK(wait_taken(false));
	r = finish();
	CHECK(WIFSIGNALED(r) && gone("zrn-padmap/pad") && gone("zrn-padmap/keyboard"));
	if (mine(true)) { type(KEY_W, 0); type(KEY_T, 0); mine(false); }
	CHECK(ctl("status", "\"active\":false")); /* the stale socket is no problem */

	step("unplugged");
	/* ---- the keyboard is unplugged while keys are held ---- */
	start("racing", "exec sleep 1.5", false);
	type(KEY_W, 1); type(KEY_T, 1); CHECK(axis(ABS_RZ) == 255);
	libevdev_uinput_destroy(src);
	src = NULL;
	usleep(200000);
	CHECK(pad_rests() && nothing_held(kbd));
	r = finish();
	CHECK(WIFEXITED(r) && WEXITSTATUS(r) == 0);
	close(src_fd);

	if (vm) {
		anywhere = true;
		/* Keys held before the game starts, hot-plugging, a keyboard with a pointer. */
		src = make_source("zrn test source keyboard", false);
		snprintf(src_node, sizeof src_node, "%s", libevdev_uinput_get_devnode(src));
		src_fd = open_node(src_node);
		type(KEY_ENTER, 1);
		CHECK(held(src_fd, KEY_ENTER));
		start("racing", "exec sleep 4", true);
		CHECK(!held(src_fd, KEY_ENTER) && pad_rests() && nothing_held(kbd));
		type(KEY_ENTER, 0);
		struct libevdev_uinput *first = src;
		src = make_source("zrn test hotplugged keyboard", true);
		mouse = find_own("zrn-padmap/mouse");
		CHECK(mouse >= 0);
		usleep(700000);
		type(KEY_W, 1); CHECK(axis(ABS_RZ) == 255); type(KEY_W, 0);
		type(BTN_LEFT, 1); CHECK(held(mouse, BTN_LEFT)); type(BTN_LEFT, 0);
		libevdev_uinput_write_event(src, EV_REL, REL_X, 7);
		libevdev_uinput_write_event(src, EV_SYN, SYN_REPORT, 0);
		usleep(20000);
		struct input_event ev[32];
		ssize_t n = read(mouse, ev, sizeof ev);
		bool moved = false;
		for (int i = 0; i < n / (ssize_t)sizeof *ev; i++)
			moved |= ev[i].type == EV_REL && ev[i].code == REL_X && ev[i].value == 7;
		CHECK(moved);
		CHECK(!held(kbd, KEY_W));
		finish();
		libevdev_uinput_destroy(first);
	}
	printf("%d checks, %d failed%s\n", checks, fails, vm ? " (with the VM part)" : "");
	end(fails != 0);
}
