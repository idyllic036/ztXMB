/* Keys in, pad and passed-on keys out. Pure logic, so it can be unit tested. */
#include "padmap.h"
#include <string.h>

void engine_init(struct engine *e, const struct profile *p,
		void (*kbd)(void *, int, int), void *data) {
	*e = (struct engine){.p = p, .kbd = kbd, .data = data, .next = 1};
}

static bool ctrl(const struct engine *e) { return e->held[KEY_LEFTCTRL] || e->held[KEY_RIGHTCTRL]; }
static bool alt(const struct engine *e) { return e->held[KEY_LEFTALT] || e->held[KEY_RIGHTALT]; }
static bool meta(const struct engine *e) { return e->held[KEY_LEFTMETA] || e->held[KEY_RIGHTMETA]; }

static bool mapped(const struct engine *e, int code) {
	for (int a = 0; a < action_count; a++)
		for (int k = 0; k < e->p->act[a].nkeys; k++)
			if (e->p->act[a].keys[k] == code && e->p->act[a].control != C_NONE)
				return true;
	return false;
}

/* Key combinations that must reach the compositor whatever the profile says. */
static bool system_chord(const struct engine *e, int code) {
	if (meta(e))
		return true;
	if (alt(e) && code == KEY_F4)
		return true;
	return ctrl(e) && alt(e) && (code == KEY_BACKSPACE || (code >= KEY_F1 && code <= KEY_F10) ||
			code == KEY_F11 || code == KEY_F12);
}

/* A modifier that drives the pad was hidden from the compositor; show it now. */
static void show_modifiers(struct engine *e, int except) {
	static const int mods[] = {KEY_LEFTCTRL, KEY_RIGHTCTRL, KEY_LEFTALT, KEY_RIGHTALT,
		KEY_LEFTSHIFT, KEY_RIGHTSHIFT};
	for (size_t i = 0; i < sizeof mods / sizeof *mods; i++)
		if (mods[i] != except && e->held[mods[i]] && !(e->route[mods[i]] & R_KBD)) {
			e->route[mods[i]] |= R_KBD;
			e->kbd(e->data, mods[i], 1);
		}
}

void engine_key(struct engine *e, int code, bool down) {
	if (code <= 0 || code >= KEY_CNT)
		return;
	if (!down) {
		if (!e->held[code] || --e->held[code])
			return;
		if (e->route[code] & R_KBD)
			e->kbd(e->data, code, 0);
		e->route[code] = 0;
		return;
	}
	if (e->held[code]++)
		return;
	e->seq[code] = e->next++;
	if (code == KEY_ESC && ctrl(e) && alt(e)) {
		e->emergency = true; /* swallowed */
		return;
	}
	if (key_reserved(code)) {
		e->route[code] = R_KBD;
	} else if (system_chord(e, code)) {
		show_modifiers(e, code);
		e->route[code] = R_KBD;
	} else {
		e->route[code] = mapped(e, code) ? R_PAD : R_KBD;
	}
	if (e->route[code] & R_KBD)
		e->kbd(e->data, code, 1);
}

void engine_release_all(struct engine *e) {
	for (int c = 0; c < KEY_CNT; c++) {
		if ((e->route[c] & R_KBD) || e->out[c])
			e->kbd(e->data, c, 0);
		e->held[c] = e->route[c] = 0;
		e->out[c] = false;
	}
	e->steer = 0;
}

static double approach(double v, double to, double step) {
	return v < to ? (v + step < to ? v + step : to) : (v - step > to ? v - step : to);
}

static bool ramp(struct engine *e, double target, int64_t now) {
	double dt = now - e->last_ms;
	e->last_ms = now;
	if (dt < 0 || dt > 20)
		dt = dt < 0 ? 0 : 20; /* the first step after a rest */
	/* Coming back towards the centre uses the release time. */
	bool back = target == 0 || e->steer * target < 0;
	int ms = back ? e->p->release_ms : e->p->attack_ms;
	if (ms <= 0) {
		if (back && target != 0) {
			e->steer = 0;
			if (e->p->attack_ms > 0)
				return true;
		}
		e->steer = target;
	} else {
		e->steer = approach(e->steer, back ? 0 : target, dt / ms);
	}
	return e->steer != target;
}

bool engine_update(struct engine *e, int64_t now, struct pad *pad) {
	uint32_t at[C_COUNT] = {0};
	bool out[KEY_CNT] = {0};
	for (int a = 0; a < action_count; a++) {
		const struct binding *b = &e->p->act[a];
		uint32_t s = 0;
		for (int k = 0; k < b->nkeys; k++)
			if ((e->route[b->keys[k]] & R_PAD) && e->seq[b->keys[k]] > s)
				s = e->seq[b->keys[k]];
		if (s > at[b->control])
			at[b->control] = s;
		if (s && b->control == C_KEY)
			out[b->outkey] = true;
	}
	for (int c = 1; c < KEY_CNT; c++)
		if (out[c] != e->out[c]) {
			e->out[c] = out[c];
			e->kbd(e->data, c, out[c]);
		}
	/* -1, 0 or 1 for a pair of opposite controls */
	int axis[6];
	for (int i = 0; i < 6; i++) {
		uint32_t n = at[C_DPAD_LEFT + 2 * i], p = at[C_DPAD_RIGHT + 2 * i];
		axis[i] = n && p ? (e->p->opposite == OPP_NEUTRAL ? 0 :
				(p > n) == (e->p->opposite == OPP_LAST) ? 1 : -1) : p ? 1 : n ? -1 : 0;
	}
	*pad = (struct pad){.hx = axis[0], .hy = axis[1], .ly = axis[3] * 32767,
		.rx = axis[4] * 32767, .ry = axis[5] * 32767,
		.lt = at[C_LT] ? 255 : 0, .rt = at[C_RT] ? 255 : 0};
	for (int c = C_A; c <= C_RS; c++)
		if (at[c])
			pad->buttons |= PAD_BTN(c);
	bool moving = ramp(e, axis[2] * e->p->max_percent / 100.0, now);
	pad->lx = e->steer * 32767;
	return moving;
}
