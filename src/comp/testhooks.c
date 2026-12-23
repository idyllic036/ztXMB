/*
 * For automated tests on the headless backend only. With ZRN_XMB_COMP_TEST set
 * to the path of a FIFO, each line written to it is a command:
 *   add NAME W H   new output, for example "add HDMI-A-1 1366 768"
 *   remove NAME    unplug it
 *   fail NAME      make its mode changes fail from now on
 *   lost           pretend that the GPU was reset
 *   sleep NAME, wake NAME   like an idle daemon
 *   gamepad PATH   read input events from the FIFO at PATH
 * With ZRN_XMB_COMP_TEST_LOG set to a program, that program stands in for
 * zrn-xmb-log and gets a "lease" on the internal panel: the output goes away,
 * and comes back when the lease ends.
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/backend/headless.h>
#include <wlr/backend/multi.h>
#include <wlr/types/wlr_output_power_management_v1.h>

#include "server.h"

static struct wlr_backend *headless;
static struct wl_event_source *source;
static int hook_fd = -1;

static void find_headless(struct wlr_backend *b, void *data) {
	if (wlr_backend_is_headless(b)) {
		headless = b;
	}
}

static void on_new(struct wl_listener *l, void *data);
static struct wl_listener new_output = {.notify = on_new};
static char next_name[64];

/* Rename before the compositor looks at it. */
static void on_new(struct wl_listener *l, void *data) {
	if (*next_name) {
		wlr_output_set_name(data, next_name);
	}
}

static void run(struct server *s, char *line) {
	char cmd[16] = "", arg[200] = "";
	int w = 0, h = 0;
	sscanf(line, "%15s %199s %d %d", cmd, arg, &w, &h);
	struct output *o, *found = NULL;
	wl_list_for_each(o, &s->outputs, link) {
		if (!strcmp(o->wlr->name, arg)) {
			found = o;
		}
	}
	if (!strcmp(cmd, "add") && w > 0 && h > 0) {
		snprintf(next_name, sizeof(next_name), "%.63s", arg);
		wlr_headless_add_output(headless, w, h);
		*next_name = '\0';
	} else if (!strcmp(cmd, "remove") && found) {
		wlr_output_destroy(found->wlr);
	} else if (!strcmp(cmd, "fail") && found) {
		found->test_fail = true;
	} else if ((!strcmp(cmd, "sleep") || !strcmp(cmd, "wake")) && found) {
		struct wlr_output_power_v1_set_mode_event e = {found->wlr,
			*cmd == 'w' ? ZWLR_OUTPUT_POWER_V1_MODE_ON :
			ZWLR_OUTPUT_POWER_V1_MODE_OFF};
		s->output_power_mode.notify(&s->output_power_mode, &e);
	} else if (!strcmp(cmd, "lost")) {
		wl_signal_emit_mutable(&s->renderer->events.lost, NULL);
	} else if (!strcmp(cmd, "gamepad")) {
		int fd = open(arg, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd >= 0) {
			gamepad_add_fd(s, fd, arg);
		}
	} else {
		wlr_log(WLR_ERROR, "test hook: bad command '%s'", line);
	}
}

static int on_input(int fd, uint32_t mask, void *data) {
	char buf[1024];
	ssize_t n = read(fd, buf, sizeof(buf) - 1);
	if (n > 0) {
		buf[n] = '\0';
		char *save = NULL;
		for (char *p = strtok_r(buf, "\n", &save); p;
				p = strtok_r(NULL, "\n", &save)) {
			run(data, p);
		}
	}
	return 0;
}

static struct { char name[64]; int width, height; } leased;

/* Returns a descriptor to pass on, or -1 without a fake lease. */
int testhooks_lease(struct output *o) {
	if (!o->s->test_mode || !getenv("ZRN_XMB_COMP_TEST_LOG")) {
		return -1;
	}
	snprintf(leased.name, sizeof(leased.name), "%s", o->wlr->name);
	leased.width = o->wlr->width ? o->wlr->width : 1920;
	leased.height = o->wlr->height ? o->wlr->height : 1080;
	wlr_output_destroy(o->wlr);
	return open("/dev/null", O_RDWR | O_CLOEXEC);
}

void testhooks_unlease(void) {
	if (*leased.name && hook_fd >= 0) {
		snprintf(next_name, sizeof(next_name), "%s", leased.name);
		wlr_headless_add_output(headless, leased.width, leased.height);
		*next_name = '\0';
	}
	*leased.name = '\0';
}

void testhooks_init(struct server *s) {
	const char *path = getenv("ZRN_XMB_COMP_TEST");
	if (!path || !*path) {
		return;
	}
	if (wlr_backend_is_multi(s->backend)) {
		wlr_multi_for_each_backend(s->backend, find_headless, NULL);
	}
	if (!headless || s->session) {
		wlr_log(WLR_ERROR, "test hooks work on the headless backend only");
		return;
	}
	s->test_mode = true;
	hook_fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (hook_fd >= 0) {
		wl_signal_add(&s->backend->events.new_output, &new_output);
		source = wl_event_loop_add_fd(s->loop, hook_fd, WL_EVENT_READABLE,
			on_input, s);
	}
	unsetenv("ZRN_XMB_COMP_TEST");
}

void testhooks_finish(struct server *s) {
	if (source) {
		wl_event_source_remove(source);
		unlisten(&new_output);
		close(hook_fd);
		hook_fd = -1;
	}
}
