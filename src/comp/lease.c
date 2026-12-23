/*
 * The log screen: while an external display is in use, the internal panel's
 * connector is leased to zrn-xmb-log, which draws on it by itself. The
 * compositor never renders to it. See "Log screen" in docs/CONTRACT.md.
 *
 * Two things about wlroots 0.20 shape this file:
 * - It may hand the leased CRTC to another output that is being switched on
 *   (realloc_crtcs() does not look at the lease). So no output is switched on
 *   while a lease exists: output.c asks lease_before_plan() first.
 * - After a hotplug event during a lease it announces the leased connector as
 *   a new output (scan_drm_connectors() takes it for unplugged). Such an
 *   output is left alone here until the lease has ended.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wlr/backend/drm.h>
#include <xf86drmMode.h>

#include "server.h"

#define END_MS 1500        /* time the program gets to clean up */
#define BACKOFF_MIN_MS 1000
#define MAX_FAILS 7        /* 1, 2, 4 ... 64 s, then wait for a new display */
#define STABLE_MS 60000    /* running this long clears the failure count */
#define VT_MS 5000         /* the VT switch that we made way for must come */

static struct {
	struct server *s;
	struct wlr_drm_lease *lease;
	struct wl_listener lease_destroy, backend_destroy;
	struct wlr_backend *backend; /* of the panel; NULL without a real lease */
	uint32_t connector;
	bool held;    /* the panel is leased (also for the fake in the tests) */
	bool ending;  /* the program was told to go */
	bool vt_hold; /* a VT switch is under way */
	unsigned want_vt;
	pid_t pid;
	int fails;
	int64_t started;
	struct wl_event_source *kill_timer, *start_timer, *vt_timer;
	bool waiting; /* start_timer runs */
	const char *cmd;
} L;

/* --- end --------------------------------------------------------------- */

static bool active(struct server *s) {
	return !s->session || s->session->active;
}

/* A program that was killed leaves its CRTC running, without a picture, and
 * wlroots does not know of that: it takes the panel for switched off. After a
 * normal end there is nothing to do here. */
static void sweep(void) {
	int fd = L.backend ? wlr_backend_get_drm_fd(L.backend) : -1;
	drmModeConnector *c = fd >= 0 ?
		drmModeGetConnectorCurrent(fd, L.connector) : NULL;
	drmModeEncoder *e = c && c->encoder_id ?
		drmModeGetEncoder(fd, c->encoder_id) : NULL;
	if (e && e->crtc_id) {
		int r = drmModeSetCrtc(fd, e->crtc_id, 0, 0, 0, NULL, 0, NULL);
		wlr_log(r ? WLR_ERROR : WLR_INFO, "log screen: panel switched off: %s",
			r ? strerror(errno) : "done");
	}
	drmModeFreeEncoder(e);
	drmModeFreeConnector(c);
	L.backend = NULL;
}

static void forget_lease(void) {
	unlisten(&L.lease_destroy);
	unlisten(&L.backend_destroy);
	L.lease = NULL;
	L.held = false;
}

/* Take the panel back. wlroots looks at all connectors again here and
 * announces the panel as a new output. */
static void take_back(void) {
	struct wlr_drm_lease *lease = L.lease;
	bool held = L.held;
	forget_lease();
	sweep();
	if (lease) {
		wlr_log(WLR_INFO, "log screen: lease ended");
		wlr_drm_lease_terminate(lease);
	} else if (held) {
		testhooks_unlease();
	}
}

/* Nothing of ours is on the panel any more: go on with what waited for it. */
static void ended(void) {
	if (L.want_vt && L.s->session) {
		wlr_session_change_vt(L.s->session, L.want_vt);
		wl_event_source_timer_update(L.vt_timer, VT_MS);
	}
	L.want_vt = 0;
	output_plan_soon(L.s);
}

static void end(void) {
	if (L.ending) {
		return;
	}
	if (L.pid > 0) {
		L.ending = true;
		kill(L.pid, SIGTERM);
		wl_event_source_timer_update(L.kill_timer, END_MS);
	} else if (L.held && active(L.s)) {
		take_back();
		ended();
	}
}

/* It did not go in time. A revoked lease can do no harm. */
static int on_kill(void *data) {
	if (L.pid > 0) {
		wlr_log(WLR_ERROR, "log screen: program does not end, killing it");
		kill(L.pid, SIGKILL);
	}
	if (L.held && active(L.s)) {
		take_back();
		ended();
	}
	return 0;
}

/* The lease ended without us, usually because the program is gone. If it is
 * not, lease_reap() must count this as a failure: `ending` stays false. */
static void lost(void) {
	forget_lease();
	if (L.pid > 0) {
		kill(L.pid, SIGTERM);
		wl_event_source_timer_update(L.kill_timer, END_MS);
	}
	output_plan_soon(L.s);
}

static void on_lease_destroy(struct wl_listener *l, void *data) {
	sweep();
	lost();
}

/* The GPU is gone, and its leases with it. */
static void on_backend_destroy(struct wl_listener *l, void *data) {
	L.backend = NULL;
	lost();
}

static void note_failure(int64_t lived) {
	if (lived >= STABLE_MS) {
		L.fails = 0;
	}
	L.fails++;
	if (L.fails > MAX_FAILS) {
		wlr_log(WLR_ERROR, "log screen: given up until a display is plugged in");
		return;
	}
	int delay = BACKOFF_MIN_MS << (L.fails - 1);
	wlr_log(WLR_ERROR, "log screen: failure %d, again in %d ms", L.fails, delay);
	wl_event_source_timer_update(L.start_timer, delay);
	L.waiting = true;
}

static void runtime_file(char *out, size_t size, const char *name) {
	snprintf(out, size, "%s/%s", getenv("XDG_RUNTIME_DIR"), name);
}

/* If it crashed, the menu would still offer the log's settings. */
static void remove_state(void) {
	char path[4096];
	runtime_file(path, sizeof(path), "zrn-xmb-log.state");
	unlink(path);
}

/* The program leaves a note while the backlight is not as it was before. */
static void restore_backlight(void) {
	char path[4096], cmd[4200];
	runtime_file(path, sizeof(path), "zrn-xmb-log.backlight");
	if (access(path, F_OK) == 0) {
		snprintf(cmd, sizeof(cmd), "exec '%s' --restore-backlight", L.cmd);
		spawn_detached(cmd);
	}
}

/* SIGCHLD */
void lease_reap(struct server *s) {
	int status;
	if (L.pid <= 0 || waitpid(L.pid, &status, WNOHANG) != L.pid) {
		return;
	}
	L.pid = 0;
	wl_event_source_timer_update(L.kill_timer, 0);
	bool wanted = L.ending;
	L.ending = false;
	remove_state();
	wlr_log(wanted ? WLR_INFO : WLR_ERROR, "log screen: program ended, %s %d",
		WIFSIGNALED(status) ? "signal" : "status",
		WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status));
	if (!wanted) {
		note_failure(now_ms() - L.started);
	}
	/* Without DRM master a lease cannot be ended: lease_session() does it. */
	if (L.held && active(s)) {
		take_back();
	}
	ended();
}

/* --- start --------------------------------------------------------------- */

static pid_t spawn(int fd) {
	pid_t compositor = getpid(), pid = fork();
	if (pid == 0) {
		char arg[16];
		child_prepare();
		/* Without the compositor there is no lease and nothing to do. */
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		if (getppid() != compositor) {
			_exit(1);
		}
		fcntl(fd, F_SETFD, 0);
		snprintf(arg, sizeof(arg), "%d", fd);
		execlp(L.cmd, L.cmd, "--lease-fd", arg, (char *)NULL);
		_exit(127);
	} else if (pid < 0) {
		wlr_log_errno(WLR_ERROR, "fork failed");
	}
	return pid;
}

/* The program is not on the panel, so nothing is. */
static void darken(struct output *o) {
	if (!o->wlr->enabled || !wlr_output_is_drm(o->wlr)) {
		return;
	}
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	wlr_output_state_set_enabled(&st, false);
	wlr_output_commit_state(o->wlr, &st);
	wlr_output_state_finish(&st);
}

/* `o` is destroyed by this if the lease works. */
static void start(struct output *o) {
	int fd = -1;
	if (wlr_output_is_drm(o->wlr)) {
		struct wlr_backend *backend = o->wlr->backend;
		wlr_log(WLR_INFO, "log screen: leasing %s", o->wlr->name);
		uint32_t connector = wlr_drm_connector_get_id(o->wlr);
		L.lease = wlr_drm_create_lease(&o->wlr, 1, &fd);
		if (!L.lease) {
			wlr_log(WLR_ERROR, "log screen: no lease, the panel stays dark");
			darken(o);
			note_failure(0);
			return;
		}
		L.backend = backend;
		L.connector = connector;
		listen(&L.lease->events.destroy, &L.lease_destroy, on_lease_destroy);
		listen(&backend->events.destroy, &L.backend_destroy, on_backend_destroy);
	} else {
		fd = testhooks_lease(o);
		if (fd < 0) {
			return;
		}
	}
	L.held = true;
	L.ending = false;
	L.started = now_ms();
	L.pid = spawn(fd);
	/* Only the program may hold it, so that the kernel cleans up after it. */
	close(fd);
	if (L.pid < 0) {
		L.pid = 0;
		take_back();
		note_failure(0);
	} else {
		wlr_log(WLR_INFO, "log screen: %s, pid %d", L.cmd, (int)L.pid);
	}
}

static int on_start_timer(void *data) {
	L.waiting = false;
	output_plan_soon(L.s);
	return 0;
}

static int on_vt_timer(void *data) {
	if (L.vt_hold && active(L.s)) { /* it was the VT we are on */
		L.vt_hold = false;
		output_plan_soon(L.s);
	}
	return 0;
}

/* --- called by the rest of the compositor ---------------------------------- */

/* False: the lease must end first. It has been asked to; the plan runs again
 * when that is done. */
bool lease_before_plan(struct server *s) {
	if (!L.held || !active(s)) {
		return true;
	}
	bool external = false, more = false;
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (out_rank(o->wlr->name) == RANK_EXTERNAL) {
			external |= o->in_layout;
			more |= (!o->in_layout && !o->failed) || o->wake;
		}
	}
	if (external && !more) {
		return true;
	}
	L.fails = 0; /* something was plugged in or out */
	end();
	return !L.held;
}

/* The outputs are settled: lease the panel if it is free now. */
void lease_after_plan(struct server *s) {
	bool external = false;
	int count = 0;
	struct output *o, *panel = NULL, *used = NULL;
	wl_list_for_each(o, &s->outputs, link) {
		enum out_rank rank = out_rank(o->wlr->name);
		if (rank == RANK_EXTERNAL && o->in_layout) {
			external = true;
			count++;
		} else if (rank == RANK_INTERNAL && o->in_layout) {
			used = o;
		} else if (rank == RANK_INTERNAL && !panel) {
			panel = o;
		}
	}
	static int last_count;
	if (count != last_count) {
		last_count = count;
		L.fails = 0;
		L.waiting = false;
	}
	if (used && !L.pid) {
		restore_backlight();
	}
	if (!external || !panel || used || L.held || s->quitting || !active(s) ||
			s->conf.no_log_screen || getenv("ZRN_XMB_NO_LOG_SCREEN")) {
		return;
	}
	if (L.pid || L.waiting || L.vt_hold || L.fails > MAX_FAILS) {
		darken(panel);
		return;
	}
	start(panel);
}

/* An output that is off gets a CRTC when it is switched on; see the top. */
bool lease_blocks(struct output *o) {
	return L.held && !o->wlr->enabled;
}

/* First give the panel back in good order: after the switch neither the
 * backlight nor the lease can be touched. */
void lease_change_vt(struct server *s, unsigned vt) {
	if (!s->session) {
		return;
	}
	if (!L.held) {
		wlr_session_change_vt(s->session, vt);
		return;
	}
	L.want_vt = vt;
	L.vt_hold = true;
	end();
}

/* The session was switched away or came back. */
void lease_session(struct server *s) {
	if (!active(s)) {
		L.want_vt = 0;
		end();
		return;
	}
	L.vt_hold = false;
	if (L.held) {
		if (L.pid > 0) {
			end();
		}
		take_back();
	}
	output_plan_soon(s);
}

void lease_init(struct server *s) {
	L.s = s;
	L.cmd = s->test_mode ? getenv("ZRN_XMB_COMP_TEST_LOG") : NULL;
	if (!L.cmd) {
		L.cmd = "zrn-xmb-log";
	}
	L.kill_timer = wl_event_loop_add_timer(s->loop, on_kill, NULL);
	L.start_timer = wl_event_loop_add_timer(s->loop, on_start_timer, NULL);
	L.vt_timer = wl_event_loop_add_timer(s->loop, on_vt_timer, NULL);
}

/* The one place that waits: the session is over, and the backend must not go
 * before the lease. */
void lease_finish(struct server *s) {
	if (L.pid > 0) {
		kill(L.pid, SIGTERM);
		for (int i = 0; i <= END_MS / 10; i++) {
			pid_t r = waitpid(L.pid, NULL, WNOHANG);
			if (r == L.pid || (r < 0 && errno != EINTR)) {
				L.pid = 0;
				break;
			}
			usleep(10000);
		}
		if (L.pid > 0) {
			kill(L.pid, SIGKILL);
			while (waitpid(L.pid, NULL, 0) < 0 && errno == EINTR) {
			}
			L.pid = 0;
		}
	}
	take_back();
	remove_state();
	restore_backlight();
	wl_event_source_remove(L.kill_timer);
	wl_event_source_remove(L.start_timer);
	wl_event_source_remove(L.vt_timer);
}
