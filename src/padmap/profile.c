/* Profiles: the default file, with the user's own changes laid over it.
 * [keys] is what the user edits; [pad] and [pad.SYSTEM] say what a game gets. */
#include "padmap.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef DATA_DIR
#define DATA_DIR "/usr/share/zrn-xmb/padmap"
#endif

static void die(const char *fmt, const char *arg) {
	fprintf(stderr, "zrn-padmap: ");
	fprintf(stderr, fmt, arg);
	fputc('\n', stderr);
	if (!isatty(1)) { /* the shell shows what it reads from stdout */
		printf(fmt, arg);
		putchar('\n');
		fflush(stdout);
	}
	exit(1);
}

const char *data_dir(void) {
	const char *d = getenv("ZRN_PADMAP_DATA");
	return d && *d ? d : DATA_DIR;
}

const char *user_dir(void) {
	static char dir[4000];
	const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
	if (x && *x == '/')
		snprintf(dir, sizeof dir, "%s/zrn-xmb/padmap", x);
	else
		snprintf(dir, sizeof dir, "%s/.config/zrn-xmb/padmap", h ? h : "");
	return dir;
}

bool id_valid(const char *id) {
	size_t n = strlen(id);
	return n && n < ID_LEN && id[0] != '-' &&
		strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-_") == n;
}

void slug(const char *in, char out[ID_LEN]) {
	size_t n = 0;
	for (; *in && n < ID_LEN - 1; in++) {
		unsigned char c = tolower((unsigned char)*in);
		if (c < 128 && (isalnum(c) || c == '_'))
			out[n++] = c;
		else if (n && out[n - 1] != '-')
			out[n++] = '-';
	}
	while (n && out[n - 1] == '-')
		n--;
	out[n] = 0;
}

static void path_of(char *buf, size_t n, const char *dir, const char *id) {
	snprintf(buf, n, "%s/%s.ini", dir, id);
}

static bool in_dir(const char *dir, const char *id) {
	char path[4200];
	path_of(path, sizeof path, dir, id);
	return !access(path, R_OK);
}

bool profile_exists(const char *id) {
	return id_valid(id) && (in_dir(data_dir(), id) || in_dir(user_dir(), id));
}

/* "W, UP" -> codes. "none" or empty clears. */
static bool parse_keys(const char *s, int keys[MAX_KEYS], int *n) {
	char buf[VALUE_LEN], *save, *t;
	snprintf(buf, sizeof buf, "%s", s);
	*n = 0;
	for (t = strtok_r(buf, ", ", &save); t; t = strtok_r(NULL, ", ", &save)) {
		if (!strcasecmp(t, "none"))
			continue;
		int k = key_parse(t);
		if (k < 0 || key_reserved(k) || *n == MAX_KEYS)
			return false;
		keys[(*n)++] = k;
	}
	return true;
}

static int number(const char *s, int def, int min, int max) {
	char *end;
	if (!s || !*s)
		return def;
	long v = strtol(s, &end, 10);
	return *end ? def : v < min ? min : v > max ? max : v;
}

static bool opposite_parse(const char *s, enum opposite *o) {
	static const char *const names[] = {"last", "neutral", "first"};
	for (int i = 0; s && i < 3; i++)
		if (!strcmp(s, names[i])) {
			*o = i;
			return true;
		}
	return false;
}

bool profile_from_ini(struct profile *p, const struct ini *builtin, const struct ini *user,
		const char *system) {
	const struct ini *layers[] = {builtin, user};
	char sys[32] = "";
	if (system && *system)
		snprintf(sys, sizeof sys, "pad.%s", system);
	p->max_percent = 100;
	for (int l = 0; l < 2; l++) {
		const struct ini *ini = layers[l];
		if (!ini)
			continue;
		const char *name = ini_get(ini, "profile", "name");
		if (name)
			snprintf(p->name, sizeof p->name, "%s", name);
		p->attack_ms = number(ini_get(ini, "steering", "attack_ms"), p->attack_ms, 0, 2000);
		p->release_ms = number(ini_get(ini, "steering", "release_ms"), p->release_ms, 0, 2000);
		p->max_percent = number(ini_get(ini, "steering", "max_percent"), p->max_percent, 10, 100);
		opposite_parse(ini_get(ini, "steering", "opposite"), &p->opposite);
		for (int a = 0; a < action_count; a++) {
			struct binding *b = &p->act[a];
			const char *id = action_names[a].id;
			const char *k = ini_get(ini, "keys", id), *c = NULL;
			enum control ctl;
			int outkey;
			if (*sys)
				c = ini_get(ini, sys, id);
			if (!c)
				c = ini_get(ini, "pad", id);
			/* The user's general [pad] does not undo a default [pad.SYSTEM]. */
			if (c && l && *sys && !ini_get(ini, sys, id) && builtin && ini_get(builtin, sys, id))
				c = NULL;
			if (k) {
				b->present = true;
				if (!parse_keys(k, b->keys, &b->nkeys))
					fprintf(stderr, "zrn-padmap: %s: bad key: %s = %s\n", p->id, id, k);
			}
			if (c) {
				b->present = true;
				if (control_parse(c, &ctl, &outkey)) {
					b->control = ctl;
					b->outkey = outkey;
				} else {
					fprintf(stderr, "zrn-padmap: %s: bad control: %s = %s\n", p->id, id, c);
				}
			}
			if (!l) {
				memcpy(b->defkeys, b->keys, sizeof b->keys);
				b->ndef = b->nkeys;
			}
		}
	}
	if (!*p->name)
		snprintf(p->name, sizeof p->name, "%s", p->id);
	return true;
}

bool profile_load(struct profile *p, const char *id, const char *system) {
	*p = (struct profile){0};
	if (!id_valid(id))
		return false;
	snprintf(p->id, sizeof p->id, "%s", id);
	struct ini def = {0}, usr = {0};
	char path[4200];
	path_of(path, sizeof path, data_dir(), id);
	p->builtin = ini_load(&def, path);
	path_of(path, sizeof path, user_dir(), id);
	p->user = ini_load(&usr, path);
	bool ok = p->builtin || p->user;
	if (ok)
		profile_from_ini(p, p->builtin ? &def : NULL, p->user ? &usr : NULL, system);
	ini_free(&def);
	ini_free(&usr);
	return ok;
}

/* ---- which profile for a game ---- */

/* " need for speed most wanted " : lower case words, one space around each */
void title_normalise(const char *in, char *out, size_t n) {
	size_t w = 0;
	out[w++] = ' ';
	for (; *in && w + 2 < n; in++) {
		unsigned char c = *in;
		if (!strncmp(in, "\xe2\x84\xa2", 3)) /* the TM sign */
			in += 2;
		else if (!strncmp(in, "\xc2\xae", 2) || !strncmp(in, "\xc2\xa9", 2)) /* (R), (C) */
			in++;
		else if (c >= 128 || isalnum(c))
			out[w++] = tolower(c);
		else if (c == '\'')
			continue;
		else if (out[w - 1] != ' ')
			out[w++] = ' ';
	}
	if (out[w - 1] != ' ')
		out[w++] = ' ';
	out[w] = 0;
}

const char *match_profile(const struct ini *assign, const struct ini *rules, const char *id,
		const char *system, const char *serial, const char *title) {
	const char *p = ini_get(assign, "games", id);
	if (p && id_valid(p))
		return p;
	char t[512], phrase[VALUE_LEN + 4];
	if (*serial)
		for (int i = 0; i < rules->n; i++)
			if (!strcmp(rules->e[i].section, "serials") && !strcasecmp(rules->e[i].key, serial))
				return rules->e[i].value;
	title_normalise(title, t, sizeof t);
	for (int i = 0; i < rules->n; i++) {
		if (strcmp(rules->e[i].section, "titles"))
			continue;
		title_normalise(rules->e[i].key, phrase, sizeof phrase);
		if (phrase[1] && strstr(t, phrase))
			return rules->e[i].value;
	}
	p = ini_get(rules, "default", system);
	return p ? p : (p = ini_get(rules, "default", "any")) ? p : "gamepad";
}

static void load_match(struct ini *assign, struct ini *rules) {
	char path[4200];
	snprintf(path, sizeof path, "%s/games.conf", user_dir());
	ini_load(assign, path);
	snprintf(path, sizeof path, "%s/match.conf", data_dir());
	ini_load(rules, path);
}

/* Lines "ID \t SYSTEM \t SERIAL \t TITLE" in, one profile per line out. */
static int cmd_match(void) {
	struct ini assign = {0}, rules = {0};
	load_match(&assign, &rules);
	char *line = NULL;
	size_t cap = 0;
	while (getline(&line, &cap, stdin) > 0) {
		char *f[4] = {"", "", "", ""}, *s = line;
		line[strcspn(line, "\n")] = 0;
		for (int i = 0; i < 4 && s; i++)
			f[i] = i < 3 ? strsep(&s, "\t") : s;
		const char *p = match_profile(&assign, &rules, f[0], f[1], f[2], f[3]);
		puts(profile_exists(p) ? p : "gamepad");
	}
	free(line);
	ini_free(&assign);
	ini_free(&rules);
	return 0;
}

/* ---- output ---- */

void json_str(FILE *f, const char *s) {
	fputc('"', f);
	for (; *s; s++) {
		unsigned char c = *s;
		if (c == '"' || c == '\\')
			fprintf(f, "\\%c", c);
		else if (c < 32)
			fprintf(f, "\\u%04x", c);
		else
			fputc(c, f);
	}
	fputc('"', f);
}

static void json_keys(const int *k, int n) {
	putchar('[');
	for (int i = 0; i < n; i++)
		printf("%s\"%s\"", i ? "," : "", key_name(k[i]));
	putchar(']');
}

static int by_name(const void *a, const void *b) { return strcmp(a, b); }

static int cmd_profiles(void) {
	static char ids[512][ID_LEN];
	int n = 0;
	const char *dirs[] = {data_dir(), user_dir()};
	for (int d = 0; d < 2; d++) {
		DIR *dir = opendir(dirs[d]);
		struct dirent *e;
		while (dir && (e = readdir(dir)) && n < 512) {
			size_t len = strlen(e->d_name);
			if (len < 5 || len - 4 >= ID_LEN || strcmp(e->d_name + len - 4, ".ini"))
				continue;
			char id[ID_LEN];
			snprintf(id, sizeof id, "%.*s", (int)(len - 4), e->d_name);
			if (id_valid(id) && !(d && in_dir(dirs[0], id)))
				strcpy(ids[n++], id);
		}
		if (dir)
			closedir(dir);
	}
	qsort(ids, n, ID_LEN, by_name);
	for (int i = 0; i < n; i++) {
		struct profile p;
		if (!profile_load(&p, ids[i], NULL))
			continue;
		/* "name" is what every other command takes; "title" is for people. */
		printf("{\"id\":\"%s\",\"name\":\"%s\",\"title\":", p.id, p.id);
		json_str(stdout, p.name);
		printf(",\"builtin\":%s,\"changed\":%s}\n", p.builtin ? "true" : "false",
				p.builtin && p.user ? "true" : "false");
	}
	return 0;
}

static int cmd_show(const char *id, const char *system) {
	struct profile p;
	if (!profile_load(&p, id, system))
		die("No such profile: %s", id);
	printf("{\"id\":\"%s\",\"name\":\"%s\",\"title\":", p.id, p.id);
	json_str(stdout, p.name);
	printf(",\"builtin\":%s,\"changed\":%s,\"steering\":{\"attack_ms\":%d,\"release_ms\":%d,"
			"\"max_percent\":%d,\"opposite\":\"%s\"},\"actions\":[",
			p.builtin ? "true" : "false", p.builtin && p.user ? "true" : "false",
			p.attack_ms, p.release_ms, p.max_percent,
			(const char *[]){"last", "neutral", "first"}[p.opposite]);
	bool first = true;
	for (int a = 0; a < action_count; a++) {
		struct binding *b = &p.act[a];
		if (!b->present || (b->control == C_NONE && !b->nkeys))
			continue;
		char ctl[64];
		control_format(b->control, b->outkey, ctl, sizeof ctl);
		printf("%s{\"action\":\"%s\",\"title\":\"%s\",\"keys\":", first ? "" : ",",
				action_names[a].id, action_names[a].label);
		json_keys(b->keys, b->nkeys);
		printf(",\"default\":");
		json_keys(b->defkeys, b->ndef);
		printf(",\"pad\":\"%s\",\"pad_title\":\"%s\"}", ctl, control_names[b->control].label);
		first = false;
	}
	printf("]}\n");
	return 0;
}

/* ---- changes: all under one lock ---- */

static void lock_user_dir(void) {
	char path[4200];
	snprintf(path, sizeof path, "%s/.lock", user_dir());
	for (char *s = path + 1; (s = strchr(s, '/')); s++) {
		*s = 0;
		mkdir(path, 0755);
		*s = '/';
	}
	int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (fd < 0 || flock(fd, LOCK_EX))
		die("Cannot write to %s", user_dir());
	/* kept until exit */
}

static void save(const struct ini *ini, const char *path) {
	if (!ini_save(ini, path))
		die("Cannot save: %s", strerror(errno));
}

static int cmd_set(const char *id, const char *what, const char *value) {
	struct profile p;
	lock_user_dir();
	if (!profile_load(&p, id, NULL))
		die("No such profile: %s", id);
	struct ini usr = {0};
	char path[4200];
	path_of(path, sizeof path, user_dir(), id);
	ini_load(&usr, path);
	char moved[256] = "";
	if (!strncmp(what, "steering.", 9)) {
		enum opposite o;
		what += 9;
		if (!strcmp(what, "opposite") ? !opposite_parse(value, &o) :
				(strcmp(what, "attack_ms") && strcmp(what, "release_ms") &&
				 strcmp(what, "max_percent")) || !*value ||
				strspn(value, "0123456789") != strlen(value) || strlen(value) > 4)
			die("Not a valid value: %s", value);
		ini_set(&usr, "steering", what, value);
	} else if (!strncmp(what, "pad.", 4)) {
		/* pad.ACTION or pad.SYSTEM.ACTION */
		char sec[32] = "pad";
		const char *act = what + 4, *dot = strchr(act, '.');
		enum control c;
		int k;
		if (dot && dot - act < 16) {
			snprintf(sec, sizeof sec, "pad.%.*s", (int)(dot - act), act);
			act = dot + 1;
		}
		if (action_find(act) < 0)
			die("No such action: %s", act);
		if (strspn(sec, "abcdefghijklmnopqrstuvwxyz0123456789.") != strlen(sec) ||
				!control_parse(value, &c, &k))
			die("No such controller button: %s", value);
		ini_set(&usr, sec, act, value);
	} else {
		int a = action_find(what), keys[MAX_KEYS], n;
		if (a < 0)
			die("No such action: %s", what);
		if (!parse_keys(value, keys, &n))
			die("This key cannot be used: %s", value);
		char text[VALUE_LEN] = "";
		for (int i = 0; i < n; i++)
			snprintf(text + strlen(text), sizeof text - strlen(text), "%s%s",
					i ? ", " : "", key_name(keys[i]));
		ini_set(&usr, "keys", what, n ? text : "none");
		/* A key does one thing: take it away from the action that had it. */
		for (int o = 0; o < action_count; o++) {
			struct binding *b = &p.act[o];
			char left[VALUE_LEN] = "";
			bool hit = false;
			for (int i = 0; o != a && i < b->nkeys; i++) {
				bool taken = false;
				for (int j = 0; j < n; j++)
					taken |= keys[j] == b->keys[i];
				hit |= taken;
				if (!taken)
					snprintf(left + strlen(left), sizeof left - strlen(left), "%s%s",
							*left ? ", " : "", key_name(b->keys[i]));
			}
			if (hit) {
				ini_set(&usr, "keys", action_names[o].id, *left ? left : "none");
				if (strlen(moved) < 200)
					snprintf(moved + strlen(moved), sizeof moved - strlen(moved), "%s\"%s\"",
							*moved ? "," : "", action_names[o].id);
			}
		}
	}
	save(&usr, path);
	printf("{\"ok\":true,\"moved_from\":[%s]}\n", moved);
	return 0;
}

static int cmd_reset(const char *id) {
	char path[4200];
	lock_user_dir();
	if (!profile_exists(id))
		die("No such profile: %s", id);
	if (!in_dir(data_dir(), id)) {
		/* A copy: back to the keys it was copied with. */
		struct ini usr = {0};
		path_of(path, sizeof path, user_dir(), id);
		ini_load(&usr, path);
		for (int a = 0; a < action_count; a++) {
			const char *o = ini_get(&usr, "original", action_names[a].id);
			char keep[VALUE_LEN];
			snprintf(keep, sizeof keep, "%s", o ? o : "");
			ini_set(&usr, "keys", action_names[a].id, o ? keep : NULL);
		}
		save(&usr, path);
		return 0;
	}
	path_of(path, sizeof path, user_dir(), id);
	if (unlink(path) && errno != ENOENT)
		die("Cannot reset: %s", strerror(errno));
	return 0;
}

static int cmd_copy(const char *id, const char *newname) {
	char path[4200], nid[ID_LEN], name[VALUE_LEN];
	struct ini all = {0}, out = {0};
	lock_user_dir();
	if (!profile_exists(id))
		die("No such profile: %s", id);
	slug(newname, nid);
	if (!id_valid(nid))
		die("Not a usable name: %s", newname);
	if (profile_exists(nid))
		die("This profile already exists: %s", nid);
	path_of(path, sizeof path, data_dir(), id);
	ini_load(&all, path);
	path_of(path, sizeof path, user_dir(), id);
	ini_load(&all, path);
	snprintf(name, sizeof name, "%s", newname);
	for (char *c = name; *c; c++)
		if ((unsigned char)*c < 32)
			*c = ' ';
	ini_set(&out, "profile", "name", name);
	for (int i = 0; i < all.n; i++) /* later entries replace earlier ones */
		if (strcmp(all.e[i].section, "profile") && strcmp(all.e[i].section, "original")) {
			ini_set(&out, all.e[i].section, all.e[i].key, all.e[i].value);
			if (!strcmp(all.e[i].section, "keys"))
				ini_set(&out, "original", all.e[i].key, all.e[i].value);
		}
	path_of(path, sizeof path, user_dir(), nid);
	save(&out, path);
	printf("{\"ok\":true,\"id\":\"%s\",\"name\":\"%s\"}\n", nid, nid);
	return 0;
}

static int cmd_delete(const char *id) {
	char path[4200];
	lock_user_dir();
	if (!id_valid(id) || in_dir(data_dir(), id) || !in_dir(user_dir(), id))
		die("Only your own profiles can be deleted: %s", id);
	path_of(path, sizeof path, user_dir(), id);
	if (unlink(path))
		die("Cannot delete: %s", strerror(errno));
	return 0;
}

static int cmd_assign(const char *game, const char *id) {
	char path[4200];
	struct ini ini = {0};
	size_t n = strlen(game);
	if (!n || n > 64 || strspn(game, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
				"0123456789-_.:") != n)
		die("Not a game id: %s", game);
	bool clear = !strcmp(id, "default");
	if (!clear && !profile_exists(id))
		die("No such profile: %s", id);
	lock_user_dir();
	snprintf(path, sizeof path, "%s/games.conf", user_dir());
	ini_load(&ini, path);
	ini_set(&ini, "games", game, clear ? NULL : id);
	save(&ini, path);
	return 0;
}

int cmd_profile(int argc, char **argv) {
	const char *c = argv[0];
	if (!strcmp(c, "profiles") && argc == 1)
		return cmd_profiles();
	if (!strcmp(c, "actions") && argc == 1) {
		for (int i = 0; i < action_count; i++)
			printf("{\"id\":\"%s\",\"label\":\"%s\"}\n", action_names[i].id, action_names[i].label);
		return 0;
	}
	if (!strcmp(c, "show") && (argc == 2 || argc == 3))
		return cmd_show(argv[1], argc == 3 ? argv[2] : NULL);
	if (!strcmp(c, "set") && argc == 4)
		return cmd_set(argv[1], argv[2], argv[3]);
	if (!strcmp(c, "reset") && argc == 2)
		return cmd_reset(argv[1]);
	if (!strcmp(c, "copy") && argc == 3)
		return cmd_copy(argv[1], argv[2]);
	if (!strcmp(c, "delete") && argc == 2)
		return cmd_delete(argv[1]);
	if (!strcmp(c, "assign") && argc == 3)
		return cmd_assign(argv[1], argv[2]);
	if (!strcmp(c, "match") && argc == 1)
		return cmd_match();
	return -1;
}
