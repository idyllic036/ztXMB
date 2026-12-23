#include "light.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "logic.h"

#define ROOT "/sys/class/backlight"
#define NOTE "zrn-xmb-log.backlight" /* "NAME VALUE" from before our change */
#define TIMEOUT_USEC 500000

bool runtime_path(char *out, size_t size, const char *name) {
	const char *dir = getenv("XDG_RUNTIME_DIR");
	return dir && *dir && (size_t)snprintf(out, size, "%s/%s", dir, name) < size;
}

static int read_value(const char *dev, const char *file) {
	char path[256];
	int v = -1;
	snprintf(path, sizeof(path), ROOT "/%s/%s", dev, file);
	FILE *f = fopen(path, "re");
	if (f) {
		if (fscanf(f, "%d", &v) != 1) {
			v = -1;
		}
		fclose(f);
	}
	return v;
}

/* Works only where a udev rule lets the user write the file. */
static bool write_direct(const char *dev, int value) {
	char path[256];
	snprintf(path, sizeof(path), ROOT "/%s/brightness", dev);
	FILE *f = fopen(path, "we");
	if (!f) {
		return false;
	}
	bool ok = fprintf(f, "%d", value) > 0;
	return fclose(f) == 0 && ok;
}

static bool note_read(char name[128], int *value) {
	char path[4096];
	if (!runtime_path(path, sizeof(path), NOTE)) {
		return false;
	}
	FILE *f = fopen(path, "re");
	bool ok = f && fscanf(f, "%127s %d", name, value) == 2 && *value >= 0 &&
		!strchr(name, '/') && *name != '.';
	if (f) {
		fclose(f);
	}
	return ok;
}

static void note_write(const char *name, int value) {
	char path[4096];
	FILE *f = runtime_path(path, sizeof(path), NOTE) ? fopen(path, "we") : NULL;
	if (f) {
		fprintf(f, "%s %d\n", name, value);
		fclose(f);
	}
}

static void note_remove(void) {
	char path[4096];
	if (runtime_path(path, sizeof(path), NOTE)) {
		unlink(path);
	}
}

/* logind lets the owner of the session in the foreground do this. */
static int call(struct light *l, int value, bool wait,
		sd_bus_message_handler_t done) {
	sd_bus_message *m = NULL;
	int r = l->bus ? sd_bus_message_new_method_call(l->bus, &m,
		"org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
		"org.freedesktop.login1.Session", "SetBrightness") : -ENOTCONN;
	if (r >= 0) {
		r = sd_bus_message_append(m, "ssu", "backlight", l->name,
			(uint32_t)value);
	}
	if (r >= 0) {
		r = wait ? sd_bus_call(l->bus, m, TIMEOUT_USEC, NULL, NULL) :
			sd_bus_call_async(l->bus, NULL, m, done, l, 5000000);
	}
	sd_bus_message_unref(m);
	return r;
}

static void warn(struct light *l, const char *why) {
	if (!l->warned) {
		fprintf(stderr, "zrn-xmb-log: cannot set the backlight %s: %s\n",
			l->name, why);
		l->warned = true;
	}
}

static int on_set(sd_bus_message *m, void *data, sd_bus_error *error) {
	if (sd_bus_message_is_method_error(m, NULL)) {
		warn(data, sd_bus_message_get_error(m)->message);
	}
	return 0;
}

static int on_sleep(sd_bus_message *m, void *data, sd_bus_error *error) {
	struct light *l = data;
	int before;
	if (sd_bus_message_read(m, "b", &before) >= 0 && !before) {
		*l->resumed = true;
	}
	return 0;
}

void light_open(struct light *l, const char *gpu, const char *connector,
		bool *resumed) {
	*l = (struct light){.before = -1, .resumed = resumed};
	if (sd_bus_open_system(&l->bus) < 0) {
		l->bus = NULL;
	} else {
		sd_bus_match_signal_async(l->bus, NULL, "org.freedesktop.login1",
			"/org/freedesktop/login1", "org.freedesktop.login1.Manager",
			"PrepareForSleep", on_sleep, NULL, l);
	}
	if (light_pick(ROOT, gpu, connector, l->name, sizeof(l->name))) {
		l->max = read_value(l->name, "max_brightness");
	}
	if (l->max <= 0) {
		*l->name = '\0';
		fprintf(stderr, "zrn-xmb-log: no backlight for %s\n", connector);
	}
}

void light_set(struct light *l, int percent) {
	if (!*l->name) {
		return;
	}
	if (l->before < 0) {
		char name[128];
		/* A note that is still there is from a run that could not clean up:
		 * what we see now is that run's value, not the user's. */
		if (!note_read(name, &l->before) || strcmp(name, l->name)) {
			l->before = read_value(l->name, "brightness");
			if (l->before < 0) {
				return;
			}
			note_write(l->name, l->before);
		}
	}
	int value = percent <= 0 ? 0 : light_raw(percent, l->max);
	if (call(l, value, false, on_set) < 0 && !write_direct(l->name, value)) {
		warn(l, "no D-Bus");
	}
}

void light_close(struct light *l, bool keep) {
	if (l->before >= 0) {
		int r = call(l, l->before, true, NULL);
		if ((r >= 0 || write_direct(l->name, l->before)) && !keep) {
			note_remove();
		}
		l->before = -1;
	}
	l->bus = sd_bus_flush_close_unref(l->bus);
}

int light_restore_note(void) {
	struct light l = {0};
	if (!note_read(l.name, &l.before)) {
		note_remove();
		return 0;
	}
	if (sd_bus_open_system(&l.bus) < 0) {
		l.bus = NULL;
	}
	int r = call(&l, l.before, true, NULL);
	bool ok = r >= 0 || write_direct(l.name, l.before);
	if (ok) {
		note_remove();
	} else {
		warn(&l, strerror(-r));
	}
	sd_bus_flush_close_unref(l.bus);
	return !ok;
}
