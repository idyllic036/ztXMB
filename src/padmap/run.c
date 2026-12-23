/* The running side: grabbed keyboards in, virtual pad and keyboard out.
 *
 * Nothing here needs to clean up for the keyboard to come back: the kernel
 * drops a grab, and releases all keys of the virtual devices, when this
 * process ends for any reason. A hang ends it too, through alarm(). */
#include "padmap.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libevdev/libevdev-uinput.h>
#include <linux/uinput.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_DEV 16
#define MAX_CLIENT 4
#define OWN "zrn-padmap"
#define BIT_LONGS(n) (((n) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))
#define TEST_BIT(a, b) ((a)[(b) / (8 * sizeof(long))] >> ((b) % (8 * sizeof(long))) & 1)

struct dev {
	int fd;
	char node[64];
	bool grabbed, pointer, dropped, writable;
	unsigned long keys[BIT_LONGS(KEY_CNT)]; /* what we have counted as held */
};
struct run {
	struct dev dev[MAX_DEV];
	int ndev;
	const char *only;
	struct libevdev_uinput *pad, *kbd, *mouse;
	struct profile profile;
	struct engine engine;
	struct pad last;
	bool paused, ending;
	int inotify, sig, sock, client[MAX_CLIENT];
	char sock_path[108];
	pid_t child;
};

static int64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void warn(const char *what) { fprintf(stderr, "zrn-padmap: %s: %s\n", what, strerror(errno)); }

/* ---- virtual devices ---- */

static struct libevdev_uinput *create(struct libevdev *d, const char *what) {
	struct libevdev_uinput *u = NULL;
	/* libevdev does not pass on "phys", so open the device ourselves. The
	 * descriptor stays open until this process ends. */
	int fd = open("/dev/uinput", O_RDWR | O_CLOEXEC);
	int r = fd < 0 ? -errno : 0;
	if (!r) {
		ioctl(fd, UI_SET_PHYS, libevdev_get_phys(d));
		r = libevdev_uinput_create_from_device(d, fd, &u);
	}
	libevdev_free(d);
	if (r < 0) {
		if (fd >= 0)
			close(fd);
		errno = -r;
		warn(what);
		return NULL;
	}
	return u;
}

/* Same names, ids, buttons and ranges as the kernel's own Xbox 360 driver. */
static struct libevdev_uinput *create_pad(void) {
	static const int buttons[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_SELECT,
		BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR};
	static const int sticks[] = {ABS_X, ABS_Y, ABS_RX, ABS_RY};
	struct libevdev *d = libevdev_new();
	libevdev_set_name(d, "Microsoft X-Box 360 pad");
	libevdev_set_phys(d, OWN "/pad");
	libevdev_set_id_bustype(d, BUS_USB);
	libevdev_set_id_vendor(d, 0x045e);
	libevdev_set_id_product(d, 0x028e);
	libevdev_set_id_version(d, 0x0110);
	for (size_t i = 0; i < sizeof buttons / sizeof *buttons; i++)
		libevdev_enable_event_code(d, EV_KEY, buttons[i], NULL);
	struct input_absinfo stick = {.minimum = -32768, .maximum = 32767, .fuzz = 16, .flat = 128};
	struct input_absinfo trigger = {.maximum = 255}, hat = {.minimum = -1, .maximum = 1};
	for (int i = 0; i < 4; i++)
		libevdev_enable_event_code(d, EV_ABS, sticks[i], &stick);
	libevdev_enable_event_code(d, EV_ABS, ABS_Z, &trigger);
	libevdev_enable_event_code(d, EV_ABS, ABS_RZ, &trigger);
	libevdev_enable_event_code(d, EV_ABS, ABS_HAT0X, &hat);
	libevdev_enable_event_code(d, EV_ABS, ABS_HAT0Y, &hat);
	return create(d, "virtual pad");
}

static struct libevdev_uinput *create_kbd(void) {
	struct libevdev *d = libevdev_new();
	libevdev_set_name(d, OWN " keyboard");
	libevdev_set_phys(d, OWN "/keyboard");
	libevdev_set_id_bustype(d, BUS_VIRTUAL);
	for (int c = 1; c < KEY_CNT; c++)
		if (c < BTN_MISC || c >= KEY_OK)
			if (libevdev_event_code_get_name(EV_KEY, c) && strncmp(key_name(c), "BTN_", 4))
				libevdev_enable_event_code(d, EV_KEY, c, NULL);
	return create(d, "virtual keyboard");
}

/* For keyboards with a built-in touchpad that are one single device. */
static struct libevdev_uinput *create_mouse(void) {
	static const int rel[] = {REL_X, REL_Y, REL_WHEEL, REL_HWHEEL, REL_WHEEL_HI_RES,
		REL_HWHEEL_HI_RES};
	struct libevdev *d = libevdev_new();
	libevdev_set_name(d, OWN " mouse");
	libevdev_set_phys(d, OWN "/mouse");
	libevdev_set_id_bustype(d, BUS_VIRTUAL);
	for (int c = BTN_LEFT; c <= BTN_TASK; c++)
		libevdev_enable_event_code(d, EV_KEY, c, NULL);
	for (size_t i = 0; i < sizeof rel / sizeof *rel; i++)
		libevdev_enable_event_code(d, EV_REL, rel[i], NULL);
	return create(d, "virtual mouse");
}

static void put(struct libevdev_uinput *u, int type, int code, int value) {
	if (u)
		libevdev_uinput_write_event(u, type, code, value);
}

static void to_kbd(void *data, int code, int down) {
	struct run *r = data;
	put(r->kbd, EV_KEY, code, down);
	put(r->kbd, EV_SYN, SYN_REPORT, 0);
}

static void pad_out(struct run *r, const struct pad *p) {
	static const int code[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_TL, BTN_TR, BTN_SELECT,
		BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR};
	struct pad *l = &r->last;
	if (p->buttons == l->buttons && p->lx == l->lx && p->ly == l->ly && p->rx == l->rx &&
			p->ry == l->ry && p->lt == l->lt && p->rt == l->rt && p->hx == l->hx && p->hy == l->hy)
		return;
	for (size_t i = 0; i < sizeof code / sizeof *code; i++)
		if ((p->buttons ^ l->buttons) >> i & 1)
			put(r->pad, EV_KEY, code[i], p->buttons >> i & 1);
	/* The kernel drops values that did not change. */
	put(r->pad, EV_ABS, ABS_X, p->lx);
	put(r->pad, EV_ABS, ABS_Y, p->ly);
	put(r->pad, EV_ABS, ABS_RX, p->rx);
	put(r->pad, EV_ABS, ABS_RY, p->ry);
	put(r->pad, EV_ABS, ABS_Z, p->lt);
	put(r->pad, EV_ABS, ABS_RZ, p->rt);
	put(r->pad, EV_ABS, ABS_HAT0X, p->hx);
	put(r->pad, EV_ABS, ABS_HAT0Y, p->hy);
	put(r->pad, EV_SYN, SYN_REPORT, 0);
	*l = *p;
}

/* ---- keyboards ---- */

/* A keyboard has letters, space and enter; power buttons and remotes do not. */
static bool is_keyboard(int fd, bool *pointer) {
	unsigned long key[BIT_LONGS(KEY_CNT)] = {0}, rel[BIT_LONGS(REL_CNT)] = {0},
		abs[BIT_LONGS(ABS_CNT)] = {0};
	char name[128] = "", phys[128] = "";
	ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
	ioctl(fd, EVIOCGPHYS(sizeof phys - 1), phys);
	if (!strncmp(name, OWN, strlen(OWN)) || !strncmp(phys, OWN, strlen(OWN)))
		return false;
	if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof key), key) < 0)
		return false;
	ioctl(fd, EVIOCGBIT(EV_REL, sizeof rel), rel);
	ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
	*pointer = TEST_BIT(rel, REL_X) && TEST_BIT(key, BTN_LEFT);
	if (TEST_BIT(abs, ABS_X) && TEST_BIT(key, BTN_LEFT))
		return false; /* an absolute pointer cannot be passed on: leave it alone */
	return TEST_BIT(key, KEY_A) && TEST_BIT(key, KEY_Z) && TEST_BIT(key, KEY_SPACE) &&
		TEST_BIT(key, KEY_ENTER);
}

/* Take the device. Whoever saw a key go down before must also see it go up,
 * so held keys are released through the device itself first. Without write
 * access, wait instead: dev_read() tries again when keys are let go. */
static void grab(struct dev *d) {
	for (int try = 0; try < 5 && !d->grabbed; try++) {
		unsigned long held[BIT_LONGS(KEY_CNT)] = {0};
		ioctl(d->fd, EVIOCGKEY(sizeof held), held);
		for (int c = 1; c < KEY_CNT; c++)
			if (TEST_BIT(held, c)) {
				if (!d->writable)
					return;
				struct input_event ev[2] = {{.type = EV_KEY, .code = c}, {.type = EV_SYN}};
				if (write(d->fd, ev, sizeof ev) < 0)
					warn("release before grab");
			}
		if (ioctl(d->fd, EVIOCGRAB, 1)) {
			warn("grab");
			return;
		}
		memset(held, 0, sizeof held);
		ioctl(d->fd, EVIOCGKEY(sizeof held), held);
		d->grabbed = true;
		for (int c = 1; c < KEY_CNT && d->grabbed; c++)
			if (TEST_BIT(held, c)) { /* pressed in between: once more */
				ioctl(d->fd, EVIOCGRAB, 0);
				d->grabbed = false;
			}
	}
	/* Forget what was queued before the grab. */
	struct input_event ev[64];
	while (read(d->fd, ev, sizeof ev) > 0)
		;
	memset(d->keys, 0, sizeof d->keys);
	d->dropped = false;
}

static void dev_release_keys(struct run *r, struct dev *d) {
	for (int c = 1; c < KEY_CNT; c++)
		if (TEST_BIT(d->keys, c))
			engine_key(&r->engine, c, false);
	memset(d->keys, 0, sizeof d->keys);
}

static void dev_remove(struct run *r, int i) {
	dev_release_keys(r, &r->dev[i]);
	close(r->dev[i].fd);
	r->dev[i] = r->dev[--r->ndev];
}

static void dev_add(struct run *r, const char *node) {
	if (r->ndev == MAX_DEV)
		return;
	for (int i = 0; i < r->ndev; i++)
		if (!strcmp(r->dev[i].node, node))
			return;
	bool pointer = false;
	int fd = open(node, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	bool writable = fd >= 0;
	if (fd < 0 && errno == EACCES)
		fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
		return; /* udev may still be setting it up; IN_ATTRIB brings us back */
	if (!is_keyboard(fd, &pointer)) {
		close(fd);
		return;
	}
	struct dev *d = &r->dev[r->ndev++];
	*d = (struct dev){.fd = fd, .pointer = pointer, .writable = writable};
	snprintf(d->node, sizeof d->node, "%s", node);
	if (pointer && !r->mouse) {
		r->mouse = create_mouse();
		usleep(300000);
	}
	if (!r->paused)
		grab(d);
}

static void dev_scan(struct run *r) {
	if (r->only) {
		dev_add(r, r->only);
		return;
	}
	DIR *dir = opendir("/dev/input");
	struct dirent *e;
	while (dir && (e = readdir(dir)))
		if (!strncmp(e->d_name, "event", 5) && strlen(e->d_name) < 16) {
			char node[64];
			snprintf(node, sizeof node, "/dev/input/%.20s", e->d_name);
			dev_add(r, node);
		}
	if (dir)
		closedir(dir);
}

static void dev_key(struct run *r, struct dev *d, int code, bool down) {
	unsigned long bit = 1ul << (code % (8 * sizeof(long)));
	unsigned long *w = &d->keys[code / (8 * sizeof(long))];
	if (!!(*w & bit) == down)
		return;
	*w ^= bit;
	engine_key(&r->engine, code, down);
}

/* After an overflow: compare with what the kernel says is held. */
static void dev_resync(struct run *r, struct dev *d) {
	unsigned long held[BIT_LONGS(KEY_CNT)] = {0};
	ioctl(d->fd, EVIOCGKEY(sizeof held), held);
	for (int c = 1; c < KEY_CNT; c++)
		if (c < BTN_MISC || c >= KEY_OK)
			dev_key(r, d, c, TEST_BIT(held, c));
}

static bool dev_read(struct run *r, struct dev *d) {
	struct input_event ev[64];
	ssize_t n;
	while ((n = read(d->fd, ev, sizeof ev)) > 0) {
		if (!d->grabbed) {
			if (!r->paused)
				grab(d);
			continue;
		}
		bool moved = false;
		for (size_t i = 0; i < n / sizeof *ev; i++) {
			struct input_event *e = &ev[i];
			if (e->type == EV_SYN && e->code == SYN_DROPPED) {
				d->dropped = true;
			} else if (e->type == EV_SYN && e->code == SYN_REPORT) {
				if (d->dropped) {
					d->dropped = false;
					dev_resync(r, d);
				}
				if (moved)
					put(r->mouse, EV_SYN, SYN_REPORT, 0);
				moved = false;
			} else if (d->dropped) {
				continue;
			} else if (e->type == EV_REL || (e->type == EV_KEY && e->code >= BTN_MOUSE &&
						e->code <= BTN_TASK)) {
				put(r->mouse, e->type, e->code, e->value);
				moved = true;
			} else if (e->type == EV_KEY && e->value != 2 && e->code < KEY_CNT) {
				dev_key(r, d, e->code, e->value);
			}
		}
	}
	return n < 0 && (errno == EAGAIN || errno == EINTR);
}

/* ---- state ---- */

static void set_paused(struct run *r, bool paused) {
	if (r->paused == paused || r->ending)
		return;
	r->paused = paused;
	/* Release everything on the virtual side before the real side is heard. */
	engine_release_all(&r->engine);
	pad_out(r, &(struct pad){0});
	for (int i = 0; i < r->ndev; i++) {
		struct dev *d = &r->dev[i];
		memset(d->keys, 0, sizeof d->keys);
		if (d->pointer && d->grabbed) {
			for (int c = BTN_LEFT; c <= BTN_TASK; c++)
				put(r->mouse, EV_KEY, c, 0);
			put(r->mouse, EV_SYN, SYN_REPORT, 0);
		}
		if (!paused) {
			grab(d);
		} else if (d->grabbed) {
			ioctl(d->fd, EVIOCGRAB, 0);
			d->grabbed = false;
		}
	}
}

/* ---- control socket ---- */

static bool socket_path(char *buf, size_t n) {
	const char *d = getenv("XDG_RUNTIME_DIR");
	return d && *d == '/' && snprintf(buf, n, "%s/zrn-padmap.sock", d) < (int)n;
}

static int socket_open(struct run *r) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	if (!socket_path(r->sock_path, sizeof r->sock_path)) {
		r->sock_path[0] = 0;
		return -1;
	}
	strcpy(a.sun_path, r->sock_path);
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	unlink(a.sun_path); /* stale: we hold the lock */
	mode_t old = umask(0177);
	int bad = fd < 0 || bind(fd, (void *)&a, sizeof a) || listen(fd, 4);
	umask(old);
	if (bad) {
		warn("control socket");
		if (fd >= 0)
			close(fd);
		r->sock_path[0] = 0;
		return -1;
	}
	return fd;
}

static void socket_accept(struct run *r) {
	int fd = accept4(r->sock, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
	struct ucred cred;
	socklen_t len = sizeof cred;
	if (fd < 0)
		return;
	if (!getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) && cred.uid == getuid())
		for (int i = 0; i < MAX_CLIENT; i++)
			if (r->client[i] < 0) {
				r->client[i] = fd;
				return;
			}
	close(fd);
}

static void socket_serve(struct run *r, int i) {
	char buf[64], out[160];
	ssize_t n = recv(r->client[i], buf, sizeof buf - 1, 0);
	if (n > 0) {
		buf[n] = 0;
		buf[strcspn(buf, "\n")] = 0;
		bool ok = true;
		if (!strcmp(buf, "pause"))
			set_paused(r, true);
		else if (!strcmp(buf, "resume"))
			set_paused(r, false);
		else
			ok = !strcmp(buf, "status");
		int grabbed = 0;
		for (int d = 0; d < r->ndev; d++)
			grabbed += r->dev[d].grabbed;
		int len = snprintf(out, sizeof out, "{\"ok\":%s,\"active\":true,\"paused\":%s,"
				"\"profile\":\"%s\",\"keyboards\":%d}\n", ok ? "true" : "false",
				r->paused ? "true" : "false", r->profile.id, grabbed);
		send(r->client[i], out, len, MSG_NOSIGNAL);
	}
	close(r->client[i]);
	r->client[i] = -1;
}

int cmd_control(const char *what) {
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	struct timeval tv = {.tv_sec = 2};
	char buf[256];
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	if (!socket_path(a.sun_path, sizeof a.sun_path) || connect(fd, (void *)&a, sizeof a)) {
		puts("{\"ok\":true,\"active\":false}"); /* no game uses the keyboard: fine */
		return 0;
	}
	ssize_t n = send(fd, what, strlen(what), MSG_NOSIGNAL) < 0 ? -1 : recv(fd, buf, sizeof buf, 0);
	if (n <= 0) {
		puts("{\"ok\":false}");
		return 1;
	}
	fwrite(buf, 1, n, stdout);
	return strncmp(buf, "{\"ok\":true", 10) ? 1 : 0;
}

/* ---- main loop ---- */

static void hotplug(struct run *r) {
	char buf[4096] __attribute__((aligned(8)));
	ssize_t n = read(r->inotify, buf, sizeof buf);
	for (char *p = buf; n > 0 && p < buf + n;) {
		struct inotify_event *e = (void *)p;
		if (e->mask & IN_Q_OVERFLOW)
			dev_scan(r);
		if (e->len && !strncmp(e->name, "event", 5) && strlen(e->name) < 16) {
			char node[64];
			snprintf(node, sizeof node, "/dev/input/%.20s", e->name);
			dev_add(r, node);
		}
		p += sizeof *e + e->len;
	}
}

/* Returns the exit status of the game. */
static int loop(struct run *r) {
	int status = 0;
	int64_t term_at = 0;
	for (;;) {
		alarm(10); /* a hang must not keep the keyboard */
		struct pad pad;
		bool moving = engine_update(&r->engine, now_ms(), &pad);
		if (!r->paused)
			pad_out(r, &pad);
		struct pollfd p[3 + MAX_CLIENT + MAX_DEV];
		int fixed = 3 + MAX_CLIENT, ndev = r->ndev;
		p[0] = (struct pollfd){r->sig, POLLIN, 0};
		p[1] = (struct pollfd){r->sock, POLLIN, 0};
		p[2] = (struct pollfd){r->inotify, POLLIN, 0};
		for (int i = 0; i < MAX_CLIENT; i++)
			p[3 + i] = (struct pollfd){r->client[i], POLLIN, 0};
		for (int i = 0; i < ndev; i++)
			p[fixed + i] = (struct pollfd){r->dev[i].fd, POLLIN, 0};
		if (poll(p, fixed + ndev, moving && !r->paused ? 5 : 3000) < 0 && errno != EINTR)
			return 1;
		if (p[0].revents) {
			struct signalfd_siginfo si;
			while (read(r->sig, &si, sizeof si) == sizeof si) {
				if (si.ssi_signo == SIGCHLD)
					continue;
				/* Give the keyboard back at once, then wait for the game. */
				set_paused(r, true);
				r->ending = true;
				if (r->child > 0)
					kill(r->child, SIGTERM);
				term_at = now_ms();
			}
			if (r->child > 0 && waitpid(r->child, &status, WNOHANG) == r->child) {
				set_paused(r, true);
				return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
			}
		}
		if (r->ending && now_ms() - term_at > 20000)
			return 128 + SIGTERM;
		for (int i = ndev; i-- > 0;)
			if (p[fixed + i].revents && !dev_read(r, &r->dev[i])) {
				fprintf(stderr, "zrn-padmap: %s is gone\n", r->dev[i].node);
				dev_remove(r, i);
			}
		if (p[2].revents && !r->only)
			hotplug(r);
		if (r->engine.emergency) {
			r->engine.emergency = false;
			fprintf(stderr, "zrn-padmap: keyboard given back (Ctrl+Alt+Esc)\n");
			set_paused(r, true);
		}
		for (int i = 0; i < MAX_CLIENT; i++)
			if (r->client[i] >= 0 && p[3 + i].revents)
				socket_serve(r, i);
		if (p[1].revents)
			socket_accept(r);
	}
}

static int exec_plain(char **cmd) {
	execvp(cmd[0], cmd);
	warn(cmd[0]);
	return 127;
}

int cmd_run(int argc, char **argv) {
	struct run r = {.sig = -1, .sock = -1, .inotify = -1};
	const char *system = NULL, *id = NULL;
	int i = 1;
	for (; i < argc && strcmp(argv[i], "--"); i++) {
		if (!strcmp(argv[i], "--system") && i + 1 < argc)
			system = argv[++i];
		else if (!strcmp(argv[i], "--only-device") && i + 1 < argc)
			r.only = argv[++i];
		else if (*argv[i] != '-' && !id)
			id = argv[i];
		else
			return -1;
	}
	if (!id || i + 1 >= argc)
		return -1;
	char **cmd = argv + i + 1;
	if (!profile_load(&r.profile, id, system)) {
		fprintf(stderr, "zrn-padmap: no such profile: %s; the keyboard stays a keyboard\n", id);
		return exec_plain(cmd);
	}
	bool any = false;
	for (int a = 0; a < action_count; a++)
		any |= r.profile.act[a].nkeys && r.profile.act[a].control != C_NONE;
	if (!any)
		return exec_plain(cmd);

	/* One at a time: a second game keeps the plain keyboard. */
	char lock[128];
	const char *rt = getenv("XDG_RUNTIME_DIR");
	int lockfd = -1;
	if (rt && snprintf(lock, sizeof lock, "%s/zrn-padmap.lock", rt) < (int)sizeof lock)
		lockfd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (lockfd < 0 || flock(lockfd, LOCK_EX | LOCK_NB)) {
		fprintf(stderr, "zrn-padmap: %s; the keyboard stays a keyboard\n",
				lockfd < 0 ? "no XDG_RUNTIME_DIR" : "already running");
		return exec_plain(cmd);
	}
	r.pad = create_pad();
	r.kbd = r.pad ? create_kbd() : NULL;
	if (!r.kbd) {
		fprintf(stderr, "zrn-padmap: no virtual pad; the keyboard stays a keyboard\n");
		if (r.pad)
			libevdev_uinput_destroy(r.pad);
		return exec_plain(cmd);
	}
	for (int c = 0; c < MAX_CLIENT; c++)
		r.client[c] = -1;
	engine_init(&r.engine, &r.profile, to_kbd, &r);

	sigset_t set, old;
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGINT);
	sigaddset(&set, SIGHUP);
	sigprocmask(SIG_BLOCK, &set, &old);
	r.sig = signalfd(-1, &set, SFD_CLOEXEC | SFD_NONBLOCK);

	/* Let the compositor open the new keyboard before the real one goes away. */
	usleep(400000);
	r.inotify = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
	inotify_add_watch(r.inotify, "/dev/input", IN_CREATE | IN_ATTRIB);
	dev_scan(&r);
	r.sock = socket_open(&r);

	pid_t child = fork();
	if (!child) {
		sigprocmask(SIG_SETMASK, &old, NULL);
		_exit(exec_plain(cmd));
	}
	r.child = child;
	int status;
	if (child < 0) {
		warn("fork");
		status = 1;
	} else {
		status = loop(&r);
	}
	for (int d = 0; d < r.ndev; d++)
		close(r.dev[d].fd);
	if (r.sock_path[0])
		unlink(r.sock_path);
	libevdev_uinput_destroy(r.pad);
	libevdev_uinput_destroy(r.kbd);
	if (r.mouse)
		libevdev_uinput_destroy(r.mouse);
	return status;
}

/* ---- capture ---- */

/* Print the next key that is pressed. Nothing is grabbed, so the caller's own
 * window sees the key as well and should ignore it. */
int cmd_capture(int argc, char **argv) {
	struct run r = {.paused = true};
	int timeout = 10000;
	if (argc == 3 && !strcmp(argv[1], "--only-device"))
		r.only = argv[2];
	else if (argc != 1)
		return -1;
	dev_scan(&r);
	if (!r.ndev) {
		fprintf(stderr, "zrn-padmap: no readable keyboard\n");
		return 1;
	}
	int64_t end = now_ms() + timeout;
	while (r.ndev && now_ms() < end) {
		struct pollfd p[MAX_DEV];
		for (int i = 0; i < r.ndev; i++)
			p[i] = (struct pollfd){r.dev[i].fd, POLLIN, 0};
		if (poll(p, r.ndev, end - now_ms()) <= 0)
			continue;
		for (int i = r.ndev; i-- > 0;) {
			struct input_event ev[64];
			ssize_t n = p[i].revents ? read(r.dev[i].fd, ev, sizeof ev) : 0;
			if (n < 0 && errno != EAGAIN)
				dev_remove(&r, i);
			for (ssize_t k = 0; k < n / (ssize_t)sizeof *ev; k++)
				if (ev[k].type == EV_KEY && ev[k].value == 1 && !key_reserved(ev[k].code) &&
						(ev[k].code < BTN_MISC || ev[k].code >= KEY_OK)) {
					puts(key_name(ev[k].code));
					return 0;
				}
		}
	}
	return 1;
}
