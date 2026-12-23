/* xdg popups of apps and layer surfaces, kept inside their output. */
#include <stdlib.h>

#include "server.h"

struct popup {
	struct wlr_xdg_popup *wlr;
	struct wlr_scene_tree *tree;
	void *owner; /* struct app or struct layer; outlives its popups */
	struct wl_listener commit, reposition, new_popup, destroy;
};

static void unconstrain(struct popup *p) {
	struct output *o;
	struct wlr_scene_node *root;
	if (*(enum owner_kind *)p->owner == OWNER_APP) {
		struct app *a = p->owner;
		o = a->output;
		root = &a->popups->node;
	} else {
		struct layer *l = p->owner;
		o = l->output;
		root = &l->scene->tree->node;
	}
	struct wlr_box box = {-16384, -16384, 32768, 32768};
	if (o) {
		int lx, ly;
		wlr_scene_node_coords(root, &lx, &ly);
		box = o->box;
		box.x -= lx;
		box.y -= ly;
	}
	/* Also schedules the configure event that every popup must get. */
	wlr_xdg_popup_unconstrain_from_box(p->wlr, &box);
}

static void on_commit(struct wl_listener *l, void *data) {
	struct popup *p = wl_container_of(l, p, commit);
	if (p->wlr->base->initial_commit) {
		unconstrain(p);
	}
}

static void on_reposition(struct wl_listener *l, void *data) {
	struct popup *p = wl_container_of(l, p, reposition);
	if (p->wlr->base->initialized) {
		unconstrain(p);
	}
}

static void on_new_popup(struct wl_listener *l, void *data) {
	struct popup *p = wl_container_of(l, p, new_popup);
	popup_create(data, p->tree, p->owner);
}

static void on_destroy(struct wl_listener *l, void *data) {
	struct popup *p = wl_container_of(l, p, destroy);
	unlisten(&p->commit);
	unlisten(&p->reposition);
	unlisten(&p->new_popup);
	unlisten(&p->destroy);
	free(p);
}

void popup_create(struct wlr_xdg_popup *popup, struct wlr_scene_tree *parent,
		void *owner) {
	struct popup *p = calloc(1, sizeof(*p));
	struct wlr_scene_tree *tree = p ?
		wlr_scene_xdg_surface_create(parent, popup->base) : NULL;
	if (!tree) {
		free(p);
		wl_resource_post_no_memory(popup->resource);
		return;
	}
	p->wlr = popup;
	p->tree = tree;
	p->owner = owner;
	listen(&popup->base->surface->events.commit, &p->commit, on_commit);
	listen(&popup->events.reposition, &p->reposition, on_reposition);
	listen(&popup->base->events.new_popup, &p->new_popup, on_new_popup);
	listen(&popup->events.destroy, &p->destroy, on_destroy);
}
