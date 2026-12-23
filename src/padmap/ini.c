/* A small INI reader and writer: [section], key = value, # comments. */
#include "padmap.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *trim(char *s) {
	while (isspace((unsigned char)*s))
		s++;
	char *end = s + strlen(s);
	while (end > s && isspace((unsigned char)end[-1]))
		*--end = 0;
	return s;
}

static void add(struct ini *ini, const char *sec, const char *key, const char *val) {
	struct ini_entry *e = realloc(ini->e, (ini->n + 1) * sizeof *e);
	if (!e)
		abort();
	ini->e = e;
	e += ini->n++;
	snprintf(e->section, sizeof e->section, "%s", sec);
	snprintf(e->key, sizeof e->key, "%s", key);
	snprintf(e->value, sizeof e->value, "%s", val);
}

bool ini_load(struct ini *ini, const char *path) {
	FILE *f = fopen(path, "re");
	if (!f)
		return false;
	char line[512], sec[32] = "";
	for (int n = 0; n < 4000 && fgets(line, sizeof line, f); n++) {
		char *s = trim(line), *eq;
		if (*s == '[') {
			s[strcspn(s, "]")] = 0;
			snprintf(sec, sizeof sec, "%.31s", s + 1);
		} else if (*s && *s != '#' && *s != ';' && (eq = strchr(s, '='))) {
			*eq = 0;
			add(ini, sec, trim(s), trim(eq + 1));
		}
	}
	fclose(f);
	return true;
}

const char *ini_get(const struct ini *ini, const char *section, const char *key) {
	for (int i = ini->n; i-- > 0;)
		if (!strcmp(ini->e[i].section, section) && !strcmp(ini->e[i].key, key))
			return ini->e[i].value;
	return NULL;
}

void ini_set(struct ini *ini, const char *section, const char *key, const char *value) {
	int w = 0;
	for (int i = 0; i < ini->n; i++)
		if (strcmp(ini->e[i].section, section) || strcmp(ini->e[i].key, key))
			ini->e[w++] = ini->e[i];
	ini->n = w;
	if (value)
		add(ini, section, key, value);
}

bool ini_save(const struct ini *ini, const char *path) {
	char tmp[4200];
	if (snprintf(tmp, sizeof tmp, "%s.XXXXXX", path) >= (int)sizeof tmp)
		return false;
	int fd = mkostemp(tmp, O_CLOEXEC);
	FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
	if (!f)
		return false;
	fchmod(fd, 0644);
	/* Group by section, in order of first use. */
	for (int i = 0; i < ini->n; i++) {
		bool seen = false;
		for (int j = 0; j < i && !seen; j++)
			seen = !strcmp(ini->e[j].section, ini->e[i].section);
		if (seen)
			continue;
		fprintf(f, "%s[%s]\n", i ? "\n" : "", ini->e[i].section);
		for (int j = i; j < ini->n; j++)
			if (!strcmp(ini->e[j].section, ini->e[i].section))
				fprintf(f, "%s = %s\n", ini->e[j].key, ini->e[j].value);
	}
	bool ok = !fflush(f) && !fsync(fd);
	ok = !fclose(f) && ok && !rename(tmp, path);
	if (!ok) {
		int err = errno;
		unlink(tmp);
		errno = err;
	}
	return ok;
}

void ini_free(struct ini *ini) {
	free(ini->e);
	*ini = (struct ini){0};
}
