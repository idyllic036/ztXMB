/* Display preferences, see display.h. Plain "key = value" lines so a
 * user can read or hand-edit the file, like comp.conf. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <wlr/util/log.h>

#include "display.h"

static struct display_pref *prefs;
static int n_prefs, cap_prefs;
static char *primary_name;

static char *conf_path(void) {
	const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	char *p = malloc(4096);
	if (!p) {
		return NULL;
	}
	if (xdg && *xdg) {
		snprintf(p, 4096, "%s/zrn-xmb/display.conf", xdg);
	} else if (home && *home) {
		snprintf(p, 4096, "%s/.config/zrn-xmb/display.conf", home);
	} else {
		free(p);
		return NULL;
	}
	return p;
}

static struct display_pref *entry(const char *name, bool create) {
	for (int i = 0; i < n_prefs; i++) {
		if (!strcmp(prefs[i].name, name)) {
			return &prefs[i];
		}
	}
	if (!create) {
		return NULL;
	}
	if (n_prefs == cap_prefs) {
		cap_prefs = cap_prefs ? cap_prefs * 2 : 8;
		prefs = realloc(prefs, cap_prefs * sizeof(*prefs));
	}
	memset(&prefs[n_prefs], 0, sizeof(*prefs));
	prefs[n_prefs].rotation = -1;
	prefs[n_prefs].name = strdup(name);
	return &prefs[n_prefs++];
}

static char *trim(char *p) {
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
		p++;
	}
	char *end = p + strlen(p);
	while (end > p && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
		*--end = '\0';
	}
	return p;
}

void display_init(void) {
	char *path = conf_path();
	FILE *f = path ? fopen(path, "re") : NULL;
	free(path);
	if (!f) {
		return; /* first run: inherit outputs.conf rules / EDID preferred */
	}
	char *line = NULL;
	size_t cap = 0;
	while (getline(&line, &cap, f) >= 0) {
		char *p = trim(line), *eq = strchr(p, '=');
		if (*p == '#' || *p == '\0' || !eq) {
			continue;
		}
		*eq = '\0';
		char *key = trim(p), *val = trim(eq + 1);
		if (!strcmp(key, "primary")) {
			free(primary_name);
			primary_name = strdup(val);
		} else if (!strcmp(strrchr(key, '.'), ".mode")) {
			struct display_pref *e = entry(key, true);
			if (e) {
				free(e->mode);
				e->mode = strdup(val);
			}
		} else if (!strcmp(strrchr(key, '.'), ".rotation")) {
			struct display_pref *e = entry(key, true);
			if (e) {
				e->rotation = atoi(val);
			}
		}
	}
	free(line);
	fclose(f);
}

static void display_save(void) {
	char *path = conf_path();
	if (!path) {
		return;
	}
	char *dir = strrchr(path, '/');
	if (dir) {
		*dir = '\0';
		mkdir(path, 0700); /* $XDG_CONFIG_HOME itself already exists */
		*dir = '/';
	}
	FILE *f = fopen(path, "we");
	if (!f) {
		wlr_log_errno(WLR_ERROR, "display: cannot write %s", path);
		free(path);
		return;
	}
	fprintf(f, "# XMB display settings only. Changed from the menu; other\n"
		"# desktop environments keep their own settings. Delete this file\n"
		"# to go back to automatic (outputs.conf, then EDID preferred).\n");
	if (primary_name) {
		fprintf(f, "primary = %s\n", primary_name);
	}
	for (int i = 0; i < n_prefs; i++) {
		if (prefs[i].mode) {
			fprintf(f, "%s.mode = %s\n", prefs[i].name, prefs[i].mode);
		}
		if (prefs[i].rotation >= 0) {
			fprintf(f, "%s.rotation = %d\n", prefs[i].name, prefs[i].rotation);
		}
	}
	fclose(f);
	free(path);
}

void display_finish(void) {
	for (int i = 0; i < n_prefs; i++) {
		free(prefs[i].name);
		free(prefs[i].mode);
	}
	free(prefs);
	prefs = NULL;
	n_prefs = cap_prefs = 0;
	free(primary_name);
	primary_name = NULL;
}

const struct display_pref *display_find(const char *name) {
	return name ? entry(name, false) : NULL;
}

const char *display_primary(void) { return primary_name; }

void display_set(const char *name, const char *mode, int rotation, int primary) {
	if (primary == 1) {
		free(primary_name);
		primary_name = strdup(name);
	} else if (primary == 2) {
		free(primary_name);
		primary_name = NULL;
	}
	if (!strcmp(mode, "keep") && rotation < 0) {
		display_save();
		return;
	}
	struct display_pref *e = entry(name, true);
	if (!e) {
		return;
	}
	if (!strcmp(mode, "auto")) {
		free(e->mode);
		e->mode = NULL;
	} else if (strcmp(mode, "keep")) {
		free(e->mode);
		e->mode = strdup(mode);
	}
	if (rotation >= 0) {
		e->rotation = rotation;
	}
	display_save();
}

void display_clear_all(void) {
	for (int i = 0; i < n_prefs; i++) {
		free(prefs[i].name);
		free(prefs[i].mode);
	}
	free(primary_name);
	primary_name = NULL;
	n_prefs = 0;
	display_save();
}
