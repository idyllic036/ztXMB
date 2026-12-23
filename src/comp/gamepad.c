/*
 * Watches gamepads for the Guide button (BTN_MODE). Never grabs a device: games
 * and the shell read the same one. Other buttons only count as user activity.
 */
#include <errno.h>
#include <fcntl.h>
#include <libudev.h>
#include <linux/input.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "server.h"

struct gamepad {
	struct wl_list link;
	struct server *s;
	int fd;
	char *node;
	struct wl_event_source *source;
};

static void gamepad_remove(struct gamepad *g) {
	wlr_log(WLR_INFO, "gamepad gone: %s", g->node);
	wl_event_source_remove(g->source);
	wl_list_remove(&g->link);
	close(g->fd);
	free(g->node);
	free(g);
}

static int on_readable(int fd, uint32_t mask, void *data) {
	struct gamepad *g = data;
	struct server *s = g->s;
	struct input_event ev[64];
	ssize_t n;
	while ((n = read(fd, ev, sizeof(ev))) > 0) {
		/* Another session has the seat: not our button press. */
		if (s->session && !s->session->active) {
			continue;
		}
		for (size_t i = 0; i < n / sizeof(*ev); i++) {
			if (ev[i].type != EV_KEY || ev[i].value != 1) {
				continue;
			}
			server_activity(s);
			if (ev[i].code == BTN_MODE) {
				shell_menu_toggle(s);
			}
		}
	}
	if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
		gamepad_remove(g); /* ENODEV: unplugged */
	}
	return 0;
}

void gamepad_add_fd(struct server *s, int fd, const char *node) {
	struct gamepad *g = calloc(1, sizeof(*g));
	if (!g) {
		close(fd);
		return;
	}
	g->s = s;
	g->fd = fd;
	g->node = strdup(node);
	g->source = wl_event_loop_add_fd(s->loop, fd, WL_EVENT_READABLE,
		on_readable, g);
	wl_list_insert(&s->gamepads, &g->link);
	wlr_log(WLR_INFO, "gamepad: %s", node);
}

static struct gamepad *find(struct server *s, const char *node) {
	struct gamepad *g;
	wl_list_for_each(g, &s->gamepads, link) {
		if (!strcmp(g->node, node)) {
			return g;
		}
	}
	return NULL;
}

static void try_open(struct server *s, struct udev_device *dev) {
	const char *node = udev_device_get_devnode(dev);
	const char *joy = udev_device_get_property_value(dev, "ID_INPUT_JOYSTICK");
	if (!node || !strstr(node, "/event") || !joy || strcmp(joy, "1") ||
			find(s, node)) {
		return;
	}
	int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		wlr_log_errno(WLR_INFO, "gamepad: cannot open %s", node);
		return;
	}
	unsigned char keys[KEY_MAX / 8 + 1] = {0};
	if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 ||
			!(keys[BTN_MODE / 8] & (1 << (BTN_MODE % 8)))) {
		close(fd);
		return;
	}
	gamepad_add_fd(s, fd, node);
}

static int on_udev(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	struct udev_device *dev = udev_monitor_receive_device(s->udev_mon);
	if (!dev) {
		return 0;
	}
	const char *action = udev_device_get_action(dev);
	const char *node = udev_device_get_devnode(dev);
	if (action && !strcmp(action, "remove")) {
		struct gamepad *g = node ? find(s, node) : NULL;
		if (g) {
			gamepad_remove(g);
		}
	} else {
		try_open(s, dev); /* "change" too: permissions may have come late */
	}
	udev_device_unref(dev);
	return 0;
}

/* Also after a VT switch: devices plugged in meanwhile were not readable. */
void gamepad_scan(struct server *s) {
	if (!s->udev) {
		return;
	}
	struct udev_enumerate *en = udev_enumerate_new(s->udev);
	udev_enumerate_add_match_subsystem(en, "input");
	udev_enumerate_add_match_property(en, "ID_INPUT_JOYSTICK", "1");
	udev_enumerate_scan_devices(en);
	struct udev_list_entry *e;
	udev_list_entry_foreach(e, udev_enumerate_get_list_entry(en)) {
		struct udev_device *dev = udev_device_new_from_syspath(s->udev,
			udev_list_entry_get_name(e));
		if (dev) {
			try_open(s, dev);
			udev_device_unref(dev);
		}
	}
	udev_enumerate_unref(en);
}

void gamepad_init(struct server *s) {
	wl_list_init(&s->gamepads);
	if (!s->session) {
		return; /* nested or headless: the host session has the gamepads */
	}
	s->udev = udev_new();
	s->udev_mon = s->udev ? udev_monitor_new_from_netlink(s->udev, "udev") : NULL;
	if (!s->udev_mon) {
		wlr_log(WLR_ERROR, "no udev monitor: gamepad hotplug is off");
	} else {
		udev_monitor_filter_add_match_subsystem_devtype(s->udev_mon, "input",
			NULL);
		udev_monitor_enable_receiving(s->udev_mon);
		s->udev_source = wl_event_loop_add_fd(s->loop,
			udev_monitor_get_fd(s->udev_mon), WL_EVENT_READABLE, on_udev, s);
	}
	gamepad_scan(s);
}

void gamepad_finish(struct server *s) {
	struct gamepad *g, *tmp;
	wl_list_for_each_safe(g, tmp, &s->gamepads, link) {
		gamepad_remove(g);
	}
	if (s->udev_source) {
		wl_event_source_remove(s->udev_source);
	}
	udev_monitor_unref(s->udev_mon);
	udev_unref(s->udev);
}
