/*
 * zrn-xmb-log: the journal as text on a leased display.
 *
 * zrn-xmb-comp leases the internal panel's connector to this program while an
 * external display shows the menu. See docs/logscreen.md.
 */
#include <errno.h>
#include <getopt.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/resource.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "journal.h"
#include "kms.h"
#include "light.h"
#include "screen.h"
#include "text.h"

#define FRAME_MS 100   /* at most ten updates a second */
#define BURST_MS 1000  /* and one a second while lines are being left out */
#define CONF_MS 50     /* editors write a file in several steps */
#define RETRY_MS 1000  /* the display refused */
#define RETRIES 10

#define STATE "zrn-xmb-log.state"

struct app {
	struct kms kms;
	struct screen screen;
	struct light light;
	struct journal journal;
	struct batch batch;
	struct strip_rect *rects;
	struct conf conf;
	char conf_dir[4096], conf_path[4200];
	int inotify, watch, signals;
	bool resumed, said_restricted;
	/* When to do it (now_ms), 0 = nothing to do. */
	int64_t conf_due, light_due, read_from;
	bool journal_new;
	int refused;
};

static int64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* --- files ------------------------------------------------------------- */

static void make_dirs(char *path) {
	for (char *p = path + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(path, 0700);
			*p = '/';
		}
	}
	mkdir(path, 0700);
}

static void watch_conf(struct app *a) {
	make_dirs(a->conf_dir);
	a->watch = inotify_add_watch(a->inotify, a->conf_dir, IN_CLOSE_WRITE |
		IN_MOVED_TO | IN_MOVED_FROM | IN_DELETE | IN_ONLYDIR);
	if (a->watch < 0) {
		fprintf(stderr, "zrn-xmb-log: cannot watch %s: %s\n", a->conf_dir,
			strerror(errno));
	}
}

static void conf_init(struct app *a) {
	const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	bool have = xdg && *xdg;
	snprintf(a->conf_dir, sizeof(a->conf_dir), "%s%s/zrn-xmb",
		have ? xdg : home ? home : "", have ? "" : "/.config");
	snprintf(a->conf_path, sizeof(a->conf_path), "%s/logscreen.conf",
		a->conf_dir);
	a->inotify = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
	watch_conf(a); /* before reading, so that no change is missed */
	conf_load(&a->conf, a->conf_path);
}

static void conf_events(struct app *a) {
	char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	ssize_t n;
	while ((n = read(a->inotify, buf, sizeof(buf))) > 0) {
		for (char *p = buf; p < buf + n;) {
			struct inotify_event *e = (struct inotify_event *)p;
			p += sizeof(*e) + e->len;
			if (e->mask & IN_IGNORED) {
				watch_conf(a); /* the directory itself was replaced */
			}
			if ((e->mask & (IN_IGNORED | IN_Q_OVERFLOW)) || (e->len &&
					!strcmp(e->name, "logscreen.conf"))) {
				a->conf_due = now_ms() + CONF_MS;
			}
		}
	}
}

/* The menu shows its log screen settings while this file exists. */
static void state_write(struct app *a) {
	char path[4096], tmp[4200];
	if (!runtime_path(path, sizeof(path), STATE)) {
		return;
	}
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	FILE *f = fopen(tmp, "we");
	if (f) {
		fprintf(f, "connector=%s\nbacklight=%s\n", a->kms.name, a->light.name);
		if (fclose(f) == 0) {
			rename(tmp, path);
		}
	}
}

static void state_remove(void) {
	char path[4096];
	if (runtime_path(path, sizeof(path), STATE)) {
		unlink(path);
	}
}

/* --- drawing ------------------------------------------------------------ */

static void draw(struct app *a) {
	if (a->kms.lit) {
		int n = screen_draw(&a->screen, a->kms.pixels, a->kms.pitch, a->rects);
		kms_dirty(&a->kms, a->rects, n);
	}
}

static void mark(struct app *a, const char *text) {
	uint32_t *row = malloc(a->screen.cols * sizeof(*row));
	if (row) {
		text_mark(text, a->screen.cols, row);
		screen_add(&a->screen, row);
		free(row);
	}
}

/* Moves the batch to the screen. True if lines had to be left out. */
static bool show_batch(struct app *a, long skipped) {
	struct batch *b = &a->batch;
	bool cut = b->dropped || skipped;
	char text[128];
	if (skipped) {
		if (skipped > 0) {
			snprintf(text, sizeof(text), "--- too fast: %ld journal entries "
				"and %lu lines left out ---", skipped, b->dropped);
		} else {
			snprintf(text, sizeof(text), "--- too fast: many lines left out ---");
		}
		mark(a, text);
	} else if (b->dropped) {
		snprintf(text, sizeof(text), "--- too fast: %lu lines left out ---",
			b->dropped);
		mark(a, text);
	}
	for (int i = 0; i < b->count; i++) {
		screen_add(&a->screen, batch_row(b, i));
	}
	batch_clear(b);
	return cut;
}

static void update(struct app *a) {
	long skipped;
	journal_read(&a->journal, &a->batch, a->conf.detailed, &skipped);
	bool cut = show_batch(a, skipped);
	draw(a);
	a->read_from = now_ms() + (cut ? BURST_MS : FRAME_MS);
}

/* From scratch: the last screenful of this boot. */
static void start_log(struct app *a) {
	journal_close(&a->journal);
	screen_clear(&a->screen);
	batch_clear(&a->batch);
	if (!journal_open(&a->journal)) {
		mark(a, "--- the journal cannot be read ---");
	} else {
		journal_start(&a->journal, &a->batch, a->conf.detailed);
		show_batch(a, 0);
		if (!a->said_restricted && journal_restricted()) {
			mark(a, "--- system messages are not readable for this user "
				"(group systemd-journal): showing the user's own ---");
		}
		a->said_restricted = true;
	}
	a->journal_new = false;
	draw(a);
}

/* --- display ------------------------------------------------------------- */

/* Make the panel and its backlight match the settings. */
static void apply(struct app *a, bool again) {
	a->light_due = 0;
	if (!a->conf.enabled) {
		if (a->kms.lit || again) {
			light_set(&a->light, 0);
			kms_light(&a->kms, false);
			journal_close(&a->journal); /* no more wake-ups either */
		}
		return;
	}
	if (!a->kms.lit || again) {
		screen_forget(&a->screen);
		int r = kms_light(&a->kms, true);
		if (r) {
			fprintf(stderr, "zrn-xmb-log: cannot light %s: %s\n", a->kms.name,
				strerror(-r));
			a->refused++;
			a->light_due = now_ms() + RETRY_MS;
			return;
		}
		fprintf(stderr, "zrn-xmb-log: %s, %dx%d, %s, %dx%d characters\n",
			a->kms.name, a->kms.mode.hdisplay, a->kms.mode.vdisplay,
			a->kms.plane ? "atomic" : "legacy", a->screen.cols, a->screen.rows);
		a->refused = 0;
		if (!a->journal.j) {
			start_log(a);
		} else {
			draw(a);
		}
	}
	light_set(&a->light, a->conf.brightness);
}

static void conf_changed(struct app *a) {
	struct conf old = a->conf;
	a->conf_due = 0;
	conf_load(&a->conf, a->conf_path);
	if (a->conf.enabled && a->kms.lit && a->conf.detailed != old.detailed) {
		start_log(a);
	}
	if (a->conf.enabled != old.enabled ||
			a->conf.brightness != old.brightness) {
		apply(a, false);
	}
}

/* --- main loop ------------------------------------------------------------- */

static int sooner(int timeout, int64_t due, int64_t now) {
	if (!due) {
		return timeout;
	}
	int left = due > now ? (int)(due - now) : 0;
	return timeout < 0 || left < timeout ? left : timeout;
}

static void bus_run(struct app *a) {
	int r;
	while (a->light.bus && (r = sd_bus_process(a->light.bus, NULL)) != 0) {
		if (r < 0) {
			a->light.bus = sd_bus_close_unref(a->light.bus);
		}
	}
}

/* Returns the exit status. */
static int run(struct app *a) {
	apply(a, true);
	while (a->refused < RETRIES) {
		bus_run(a);
		int64_t now = now_ms();
		if (a->resumed) { /* video memory may be gone */
			a->resumed = false;
			apply(a, true);
		}
		if (a->light_due && now >= a->light_due) {
			apply(a, false);
		}
		if (a->conf_due && now >= a->conf_due) {
			conf_changed(a);
		}
		bool follow = a->journal.j && a->kms.lit;
		now = now_ms();
		if (follow && a->journal_new && now >= a->read_from) {
			a->journal_new = false;
			update(a);
			continue; /* it may have taken a while */
		}

		int timeout = sooner(-1, a->conf_due, now);
		timeout = sooner(timeout, a->light_due, now);
		struct pollfd fd[4] = {
			{a->signals, POLLIN, 0}, {a->inotify, POLLIN, 0}, {-1, 0, 0},
			{-1, POLLIN, 0},
		};
		if (a->light.bus) {
			uint64_t until;
			fd[2].fd = sd_bus_get_fd(a->light.bus);
			fd[2].events = sd_bus_get_events(a->light.bus);
			if (sd_bus_get_timeout(a->light.bus, &until) >= 0 &&
					until != UINT64_MAX) {
				timeout = sooner(timeout, until / 1000 + 1, now);
			}
		}
		if (follow && (a->journal_new || now < a->read_from)) {
			/* Look away until the next update is due. */
			timeout = sooner(timeout, a->read_from, now);
		} else if (follow) {
			fd[3].fd = sd_journal_get_fd(a->journal.j);
			if (fd[3].fd < 0) { /* no inotify: look now and then */
				a->journal_new = true;
				a->read_from = now + 1000;
				timeout = sooner(timeout, a->read_from, now);
			}
		}
		if (poll(fd, 4, timeout) < 0 && errno != EINTR) {
			return 1;
		}
		if (fd[0].revents) {
			return 0;
		}
		if (fd[1].revents) {
			conf_events(a);
		}
		if (fd[3].revents && sd_journal_process(a->journal.j) !=
				SD_JOURNAL_NOP) {
			a->journal_new = true;
		}
	}
	return 1;
}

/* --- set-up ------------------------------------------------------------------ */

static void be_modest(void) {
	setpriority(PRIO_PROCESS, 0, 19);
	syscall(SYS_ioprio_set, 1, 0, 3 << 13); /* this process, class idle */
}

/* For tests: draws "PRIORITY SOURCE TEXT" lines from stdin into a PPM file. */
static int render(const char *path, const char *size) {
	int w = 0, h = 0;
	struct screen s;
	if (sscanf(size, "%dx%d", &w, &h) != 2 || !screen_init(&s, w, h)) {
		return 1;
	}
	uint32_t *rows = malloc(10 * s.cols * sizeof(*rows));
	uint32_t *pix = malloc((size_t)w * h * 4);
	struct strip_rect *rects = malloc(s.rows * sizeof(*rects));
	FILE *f = fopen(path, "we");
	if (!rows || !pix || !rects || !f) {
		return 1;
	}
	char *line = NULL;
	size_t cap = 0;
	ssize_t n;
	while ((n = getline(&line, &cap, stdin)) > 0) {
		char id[64] = "";
		int prio = 6, at = 0;
		if (sscanf(line, "%d %63s %n", &prio, id, &at) < 2) {
			continue;
		}
		int count = text_entry("20:15:07", log_source(id), line + at, n - at,
			prio, s.cols, rows, 10);
		for (int i = 0; i < count; i++) {
			screen_add(&s, rows + i * s.cols);
		}
		screen_draw(&s, (uint8_t *)pix, w * 4, rects);
	}
	fprintf(f, "P6 %d %d 255\n", w, h);
	for (int i = 0; i < w * h; i++) {
		fputc(pix[i] >> 16 & 255, f);
		fputc(pix[i] >> 8 & 255, f);
		fputc(pix[i] & 255, f);
	}
	printf("%dx%d characters of %dx%d pixels\n", s.cols, s.rows, s.cw, s.ch);
	free(line);
	free(rects);
	free(pix);
	free(rows);
	screen_finish(&s);
	return fclose(f) != 0;
}

static int usage(FILE *f) {
	fputs("usage: zrn-xmb-log --lease-fd N\n"
		"       zrn-xmb-log --restore-backlight\n"
		"       zrn-xmb-log --render FILE.ppm WIDTHxHEIGHT < LINES\n", f);
	return f == stdout ? 0 : 2;
}

/* From here on there is something to put back: end in good order. Before, a
 * signal just ends the program, however long the set-up takes. */
static void catch_signals(struct app *a) {
	sigset_t set;
	sigemptyset(&set);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGINT);
	sigaddset(&set, SIGHUP);
	sigprocmask(SIG_BLOCK, &set, NULL);
	signal(SIGPIPE, SIG_IGN);
	a->signals = signalfd(-1, &set, SFD_CLOEXEC | SFD_NONBLOCK);
}

int main(int argc, char **argv) {
	static struct app a;
	int fd = -1, c;
	static const struct option options[] = {
		{"lease-fd", required_argument, NULL, 'l'},
		{"restore-backlight", no_argument, NULL, 'b'},
		{"render", required_argument, NULL, 'r'},
		{"help", no_argument, NULL, 'h'},
		{0},
	};
	while ((c = getopt_long(argc, argv, "h", options, NULL)) != -1) {
		switch (c) {
		case 'l':
			fd = atoi(optarg);
			break;
		case 'b':
			return light_restore_note();
		case 'r':
			return optind < argc ? render(optarg, argv[optind]) : usage(stderr);
		default:
			return usage(c == 'h' ? stdout : stderr);
		}
	}
	if (fd < 3) {
		return usage(stderr);
	}
	be_modest();

	int status = 1;
	if (kms_open(&a.kms, fd) && screen_init(&a.screen, a.kms.mode.hdisplay,
			a.kms.mode.vdisplay) &&
			batch_init(&a.batch, a.screen.cols, a.screen.rows - 1) &&
			(a.rects = calloc(a.screen.rows, sizeof(*a.rects)))) {
		catch_signals(&a);
		conf_init(&a);
		light_open(&a.light, a.kms.gpu, a.kms.name, &a.resumed);
		state_write(&a);
		status = run(&a);
		state_remove();
		/* While the panel is off the driver may forget the value: then the
		 * compositor sets it again once the panel is on. */
		light_close(&a.light, !a.kms.lit);
		journal_close(&a.journal);
	}
	kms_close(&a.kms);
	batch_finish(&a.batch);
	screen_finish(&a.screen);
	free(a.rects);
	return status;
}
