/* Pointer motion and focus, cursor image and hiding, constraints, drags. */
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <wlr/util/region.h>

#include "server.h"

/* --- cursor image ------------------------------------------------------------- */

void cursor_apply(struct server *s) {
	if (s->cursor_idle || s->menu_shown || s->cursor_kind == CURSOR_NONE) {
		wlr_cursor_unset_image(s->cursor);
	} else if (s->cursor_kind == CURSOR_SURFACE) {
		wlr_cursor_set_surface(s->cursor, s->cursor_surface, s->cursor_hx,
			s->cursor_hy);
	} else {
		wlr_cursor_set_xcursor(s->cursor, s->xcursor,
			s->cursor_kind == CURSOR_NAMED ? s->cursor_name : "default");
	}
}

static void on_cursor_surface_destroy(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_surface_destroy);
	unlisten(&s->cursor_surface_destroy);
	s->cursor_surface = NULL;
	s->cursor_kind = CURSOR_NONE;
	cursor_apply(s);
}

static void set_cursor(struct server *s, enum cursor_kind kind,
		const char *name, struct wlr_surface *surface, int hx, int hy) {
	unlisten(&s->cursor_surface_destroy);
	s->cursor_kind = kind;
	s->cursor_name = name;
	s->cursor_surface = surface;
	s->cursor_hx = hx;
	s->cursor_hy = hy;
	if (surface) {
		listen(&surface->events.destroy, &s->cursor_surface_destroy,
			on_cursor_surface_destroy);
	}
	cursor_apply(s);
}

static int on_cursor_timeout(void *data) {
	struct server *s = data;
	s->cursor_idle = true;
	cursor_apply(s);
	return 0;
}

static void cursor_wake(struct server *s) {
	server_activity(s);
	if (s->conf.cursor_hide_ms > 0) {
		wl_event_source_timer_update(s->cursor_timer, s->conf.cursor_hide_ms);
	}
	if (s->cursor_idle) {
		s->cursor_idle = false;
		cursor_apply(s);
	}
}

/* Only the client under the pointer may set the image. */
static void on_request_cursor(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, request_cursor);
	struct wlr_seat_pointer_request_set_cursor_event *e = data;
	if (e->seat_client == s->seat->pointer_state.focused_client) {
		set_cursor(s, e->surface ? CURSOR_SURFACE : CURSOR_NONE, NULL,
			e->surface, e->hotspot_x, e->hotspot_y);
	}
}

static void on_request_shape(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, request_shape);
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *e = data;
	if (e->device_type == WLR_CURSOR_SHAPE_MANAGER_V1_DEVICE_TYPE_POINTER &&
			e->seat_client == s->seat->pointer_state.focused_client) {
		set_cursor(s, CURSOR_NAMED, wlr_cursor_shape_v1_name(e->shape), NULL,
			0, 0);
	}
}

/* --- what is under the pointer --------------------------------------------------- */

static struct wlr_surface *surface_at(struct server *s, double *sx, double *sy,
		void **owner) {
	*owner = NULL;
	struct wlr_scene_node *node = wlr_scene_node_at(&s->scene->tree.node,
		s->cursor->x, s->cursor->y, sx, sy);
	if (!node) {
		return NULL;
	}
	struct wlr_surface *surface = NULL;
	if (node->type == WLR_SCENE_NODE_BUFFER) {
		struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(
			wlr_scene_buffer_from_node(node));
		surface = ss ? ss->surface : NULL;
	}
	while (node && !node->data) {
		node = node->parent ? &node->parent->node : NULL;
	}
	*owner = node ? node->data : NULL;
	return surface;
}

static uint32_t time_msec(void) {
	return (uint32_t)now_ms();
}

/* Give the pointer to what is under it now. */
static void pointer_focus(struct server *s, uint32_t time, bool motion) {
	struct wlr_seat *seat = s->seat;
	double sx, sy;
	/* While a button is held the surface keeps the pointer, even outside. */
	if (seat->pointer_state.button_count > 0 && !seat->drag &&
			seat->pointer_state.focused_surface) {
		if (motion) {
			wlr_seat_pointer_notify_motion(seat, time,
				s->cursor->x - s->grab_x, s->cursor->y - s->grab_y);
		}
		return;
	}
	void *owner;
	struct wlr_surface *surface = surface_at(s, &sx, &sy, &owner);
	struct wlr_seat_client *before = seat->pointer_state.focused_client;
	if (!surface) {
		wlr_seat_pointer_notify_clear_focus(seat);
		if (s->cursor_kind != CURSOR_DEFAULT && !seat->drag) {
			set_cursor(s, CURSOR_DEFAULT, NULL, NULL, 0, 0);
		}
		return;
	}
	if (surface != seat->pointer_state.focused_surface) {
		wlr_seat_pointer_notify_enter(seat, surface, sx, sy);
		/* The next client may not set an image at all. */
		if (seat->pointer_state.focused_client != before) {
			set_cursor(s, CURSOR_DEFAULT, NULL, NULL, 0, 0);
		}
	}
	if (motion) {
		wlr_seat_pointer_notify_motion(seat, time, sx, sy);
	}
}

static void on_refresh(void *data) {
	struct server *s = data;
	s->refresh_idle = NULL;
	if (s->pointer_count > 0) {
		pointer_focus(s, time_msec(), false);
		pointer_update_constraint(s);
	}
}

/* Something moved under the pointer. Wait for the client's commit to be
 * complete: a surface that is just being mapped has no buffer in the scene. */
void pointer_refresh(struct server *s) {
	if (!s->refresh_idle && !s->quitting) {
		s->refresh_idle = wl_event_loop_add_idle(s->loop, on_refresh, s);
	}
}

/* --- constraints: games lock or confine the pointer ---------------------------------- */

static void on_constraint_destroy(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, constraint_destroy);
	unlisten(&s->constraint_destroy);
	s->constraint = NULL;
}

/* Layout position of a surface that has pointer focus. */
static bool focus_origin(struct server *s, struct wlr_surface *surface,
		double *ox, double *oy) {
	double sx, sy;
	void *owner;
	if (surface_at(s, &sx, &sy, &owner) != surface) {
		return false;
	}
	*ox = s->cursor->x - sx;
	*oy = s->cursor->y - sy;
	return true;
}

/* A constraint is active while its surface has both pointer and keyboard. */
void pointer_update_constraint(struct server *s) {
	struct wlr_surface *surface = s->seat->pointer_state.focused_surface;
	struct wlr_surface *kb = s->seat->keyboard_state.focused_surface;
	struct wlr_pointer_constraint_v1 *want = NULL;
	if (surface && kb && wlr_surface_get_root_surface(surface) ==
			wlr_surface_get_root_surface(kb)) {
		want = wlr_pointer_constraints_v1_constraint_for_surface(
			s->constraints, surface, s->seat);
	}
	struct wlr_pointer_constraint_v1 *old = s->constraint;
	if (want == old) {
		return;
	}
	if (old) {
		unlisten(&s->constraint_destroy);
		s->constraint = NULL;
		/* Put the cursor where the game drew its own. */
		double ox, oy;
		if (old->type == WLR_POINTER_CONSTRAINT_V1_LOCKED &&
				old->current.cursor_hint.enabled &&
				focus_origin(s, old->surface, &ox, &oy)) {
			wlr_cursor_warp(s->cursor, NULL, ox + old->current.cursor_hint.x,
				oy + old->current.cursor_hint.y);
		}
		wlr_pointer_constraint_v1_send_deactivated(old); /* may free it */
	}
	if (want) {
		s->constraint = want;
		listen(&want->events.destroy, &s->constraint_destroy,
			on_constraint_destroy);
		wlr_pointer_constraint_v1_send_activated(want);
	}
}

static void on_new_constraint(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_constraint);
	pointer_update_constraint(s);
}

/* Cut a movement down to what the active constraint allows. */
static bool constrain(struct server *s, double *dx, double *dy) {
	struct wlr_pointer_constraint_v1 *c = s->constraint;
	if (!c) {
		return true;
	}
	if (c->type == WLR_POINTER_CONSTRAINT_V1_LOCKED) {
		return false;
	}
	double ox, oy, nx, ny;
	if (!focus_origin(s, c->surface, &ox, &oy)) {
		return true;
	}
	double sx = s->cursor->x - ox, sy = s->cursor->y - oy;
	if (!wlr_region_confine(&c->region, sx, sy, sx + *dx, sy + *dy, &nx, &ny)) {
		return false;
	}
	*dx = nx - sx;
	*dy = ny - sy;
	return true;
}

/* --- events ------------------------------------------------------------------------------ */

static void moved(struct server *s, uint32_t time) {
	wlr_scene_node_set_position(&s->drag_tree->node, (int)round(s->cursor->x),
		(int)round(s->cursor->y));
	struct output *o = output_at(s, s->cursor->x, s->cursor->y);
	if (o && o != s->focused_output) {
		s->focused_output = o;
		focus_update(s);
	}
	pointer_focus(s, time, true);
	pointer_update_constraint(s);
}

static void on_motion(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_motion);
	struct wlr_pointer_motion_event *e = data;
	cursor_wake(s);
	wlr_relative_pointer_manager_v1_send_relative_motion(s->relative_mgr,
		s->seat, (uint64_t)e->time_msec * 1000, e->delta_x, e->delta_y,
		e->unaccel_dx, e->unaccel_dy);
	double dx = e->delta_x, dy = e->delta_y;
	if (constrain(s, &dx, &dy)) {
		wlr_cursor_move(s->cursor, &e->pointer->base, dx, dy);
		moved(s, e->time_msec);
	}
}

static void on_motion_abs(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_motion_abs);
	struct wlr_pointer_motion_absolute_event *e = data;
	cursor_wake(s);
	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(s->cursor, &e->pointer->base, e->x,
		e->y, &lx, &ly);
	double dx = lx - s->cursor->x, dy = ly - s->cursor->y;
	wlr_relative_pointer_manager_v1_send_relative_motion(s->relative_mgr,
		s->seat, (uint64_t)e->time_msec * 1000, dx, dy, dx, dy);
	if (constrain(s, &dx, &dy)) {
		wlr_cursor_move(s->cursor, &e->pointer->base, dx, dy);
		moved(s, e->time_msec);
	}
}

static void click_focus(struct server *s) {
	double sx, sy;
	void *owner;
	if (!surface_at(s, &sx, &sy, &owner) || !owner) {
		return;
	}
	if (*(enum owner_kind *)owner == OWNER_LAYER) {
		struct layer *y = owner;
		if (y->wlr->current.keyboard_interactive ==
				ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND) {
			s->focused_layer = y;
			focus_update(s);
		}
		return;
	}
	struct app *a = owner;
	if (!a->unmanaged && (a != s->active || s->focused_layer)) {
		focus_app(s, a);
	}
}

static void on_button(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_button);
	struct wlr_pointer_button_event *e = data;
	cursor_wake(s);
	input_eat_super(s);
	bool pressed = e->state == WL_POINTER_BUTTON_STATE_PRESSED;
	if (pressed && s->seat->pointer_state.button_count == 0) {
		click_focus(s);
		s->grab_x = s->cursor->x - s->seat->pointer_state.sx;
		s->grab_y = s->cursor->y - s->seat->pointer_state.sy;
	}
	wlr_seat_pointer_notify_button(s->seat, e->time_msec, e->button, e->state);
	if (!pressed && s->seat->pointer_state.button_count == 0) {
		pointer_focus(s, e->time_msec, false);
		pointer_update_constraint(s);
	}
}

static void on_axis(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_axis);
	struct wlr_pointer_axis_event *e = data;
	cursor_wake(s);
	input_eat_super(s);
	wlr_seat_pointer_notify_axis(s->seat, e->time_msec, e->orientation,
		e->delta, e->delta_discrete, e->source, e->relative_direction);
}

static void on_frame(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, cursor_frame);
	wlr_seat_pointer_notify_frame(s->seat);
}

/* --- drag and drop ------------------------------------------------------------------------- */

static void on_request_drag(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, request_drag);
	struct wlr_seat_request_start_drag_event *e = data;
	if (wlr_seat_validate_pointer_grab_serial(s->seat, e->origin, e->serial)) {
		wlr_seat_start_pointer_drag(s->seat, e->drag, e->serial);
	} else {
		wlr_data_source_destroy(e->drag->source);
	}
}

static void on_drag_destroy(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, drag_destroy);
	unlisten(&s->drag_destroy);
	/* The grab hid focus changes from the seat. */
	focus_update(s);
}

static void on_start_drag(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, start_drag);
	struct wlr_drag *drag = data;
	listen(&drag->events.destroy, &s->drag_destroy, on_drag_destroy);
	if (drag->icon) {
		wlr_scene_drag_icon_create(s->drag_tree, drag->icon);
	}
}

void pointer_add(struct server *s, struct wlr_input_device *dev) {
	wlr_cursor_attach_input_device(s->cursor, dev);
	cursor_wake(s);
}

void pointer_init(struct server *s) {
	const char *size = getenv("XCURSOR_SIZE");
	int px = size ? atoi(size) : 0;
	s->xcursor = wlr_xcursor_manager_create(getenv("XCURSOR_THEME"),
		px > 0 && px <= 512 ? px : 24);
	s->cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(s->cursor, s->layout);
	s->cursor_timer = wl_event_loop_add_timer(s->loop, on_cursor_timeout, s);
	s->cursor_idle = true;
	s->relative_mgr = wlr_relative_pointer_manager_v1_create(s->display);
	s->constraints = wlr_pointer_constraints_v1_create(s->display);
	listen(&s->constraints->events.new_constraint, &s->new_constraint,
		on_new_constraint);
	listen(&wlr_cursor_shape_manager_v1_create(s->display, 1)
		->events.request_set_shape, &s->request_shape, on_request_shape);
	listen(&s->cursor->events.motion, &s->cursor_motion, on_motion);
	listen(&s->cursor->events.motion_absolute, &s->cursor_motion_abs,
		on_motion_abs);
	listen(&s->cursor->events.button, &s->cursor_button, on_button);
	listen(&s->cursor->events.axis, &s->cursor_axis, on_axis);
	listen(&s->cursor->events.frame, &s->cursor_frame, on_frame);
	listen(&s->seat->events.request_set_cursor, &s->request_cursor,
		on_request_cursor);
	listen(&s->seat->events.request_start_drag, &s->request_drag,
		on_request_drag);
	listen(&s->seat->events.start_drag, &s->start_drag, on_start_drag);
}

void pointer_finish(struct server *s) {
	struct wl_listener *all[] = {&s->new_constraint, &s->request_shape,
		&s->cursor_motion, &s->cursor_motion_abs, &s->cursor_button,
		&s->cursor_axis, &s->cursor_frame, &s->request_cursor,
		&s->request_drag, &s->start_drag, &s->cursor_surface_destroy,
		&s->constraint_destroy, &s->drag_destroy};
	for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++) {
		unlisten(all[i]);
	}
	wl_event_source_remove(s->cursor_timer);
	if (s->refresh_idle) {
		wl_event_source_remove(s->refresh_idle);
	}
}
