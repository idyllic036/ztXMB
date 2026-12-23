/* zrn-padmap: a keyboard-driven Xbox 360 pad. Shared types. */
#pragma once
#include <linux/input-event-codes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define MAX_KEYS 4      /* keys per action */
#define ID_LEN 33
#define VALUE_LEN 160

/* ---- names (names.c) ---- */
enum control {
	C_NONE, C_A, C_B, C_X, C_Y, C_LB, C_RB, C_BACK, C_START, C_GUIDE, C_LS, C_RS,
	C_LT, C_RT,
	/* pairs: negative side first */
	C_DPAD_LEFT, C_DPAD_RIGHT, C_DPAD_UP, C_DPAD_DOWN,
	C_LS_LEFT, C_LS_RIGHT, C_LS_UP, C_LS_DOWN,
	C_RS_LEFT, C_RS_RIGHT, C_RS_UP, C_RS_DOWN,
	C_KEY, /* another keyboard key, "key:NAME" */
	C_COUNT
};
struct named { const char *id, *label; };
extern const struct named control_names[C_COUNT];
extern const struct named action_names[];
extern const int action_count;
#define MAX_ACTIONS 64

int action_find(const char *id);
bool control_parse(const char *s, enum control *c, int *outkey);
void control_format(enum control c, int outkey, char *buf, size_t n);
int key_parse(const char *s);            /* -1 if unknown */
const char *key_name(int code);          /* without KEY_ */
bool key_reserved(int code);             /* always goes to the compositor */

/* ---- ini files (ini.c) ---- */
struct ini_entry { char section[32], key[80], value[VALUE_LEN]; };
struct ini { struct ini_entry *e; int n; };
bool ini_load(struct ini *ini, const char *path);  /* appends; later entries win */
const char *ini_get(const struct ini *ini, const char *section, const char *key);
void ini_set(struct ini *ini, const char *section, const char *key, const char *value);
bool ini_save(const struct ini *ini, const char *path); /* atomic */
void ini_free(struct ini *ini);

/* ---- profiles (profile.c) ---- */
enum opposite { OPP_LAST, OPP_NEUTRAL, OPP_FIRST };
struct binding {
	int keys[MAX_KEYS], nkeys;
	int defkeys[MAX_KEYS], ndef;
	enum control control;
	int outkey;
	bool present;
};
struct profile {
	char id[ID_LEN], name[VALUE_LEN];
	bool builtin, user;
	struct binding act[MAX_ACTIONS];
	int attack_ms, release_ms, max_percent;
	enum opposite opposite;
};
bool id_valid(const char *id);
void slug(const char *in, char out[ID_LEN]);
const char *user_dir(void);
const char *data_dir(void);
bool profile_exists(const char *id);
bool profile_load(struct profile *p, const char *id, const char *system);
bool profile_from_ini(struct profile *p, const struct ini *builtin, const struct ini *user,
		const char *system);
/* The profile for a game: assigned, by serial, by title, then the default. */
const char *match_profile(const struct ini *assign, const struct ini *rules, const char *id,
		const char *system, const char *serial, const char *title);
void title_normalise(const char *in, char *out, size_t n);
int cmd_profile(int argc, char **argv);  /* profiles, show, actions, set, reset, ... */
void json_str(FILE *f, const char *s);

/* ---- mapping logic (engine.c): no devices, no clock ---- */
struct pad {
	uint16_t buttons;            /* bit (control - C_A) */
	int16_t lx, ly, rx, ry;
	uint8_t lt, rt;
	int8_t hx, hy;
};
#define PAD_BTN(c) (1u << ((c) - C_A))
struct engine {
	const struct profile *p;
	uint8_t held[KEY_CNT];       /* how many keyboards hold the key */
	uint8_t route[KEY_CNT];      /* where its press went: R_PAD, R_KBD */
	bool out[KEY_CNT];           /* keys held by "key:" controls */
	uint32_t seq[KEY_CNT], next;
	double steer;                /* ramped left stick X, -1..1 */
	int64_t last_ms;
	bool emergency;              /* set by Ctrl+Alt+Esc; the caller clears it */
	void (*kbd)(void *data, int code, int down);
	void *data;
};
enum { R_PAD = 1, R_KBD = 2 };
void engine_init(struct engine *e, const struct profile *p,
		void (*kbd)(void *, int, int), void *data);
void engine_key(struct engine *e, int code, bool down);
void engine_release_all(struct engine *e);
/* Work out the pad; true while the steering ramp is still moving. */
bool engine_update(struct engine *e, int64_t now_ms, struct pad *pad);

/* ---- devices (run.c) ---- */
int cmd_run(int argc, char **argv);
int cmd_capture(int argc, char **argv);
int cmd_control(const char *what);
