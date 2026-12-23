#include "journal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "text.h"

#define LOOK_BACK 20000       /* entries searched for the first screenful */
#define BUDGET_USEC 25000     /* for one update */
#define FIELD_MAX 16384       /* bytes looked at of one field */

static uint64_t usec(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000ull + t.tv_nsec / 1000;
}

bool journal_open(struct journal *j) {
	*j = (struct journal){0};
	int r = sd_journal_open(&j->j, SD_JOURNAL_LOCAL_ONLY);
	sd_id128_t boot;
	if (r < 0) {
		fprintf(stderr, "zrn-xmb-log: no journal: %s\n", strerror(-r));
		j->j = NULL;
		return false;
	}
	if (sd_id128_get_boot(&boot) >= 0) {
		char match[9 + SD_ID128_STRING_MAX] = "_BOOT_ID=";
		sd_id128_to_string(boot, match + 9);
		sd_journal_add_match(j->j, match, 0);
	}
	sd_journal_set_data_threshold(j->j, FIELD_MAX);
	/* Creates the watch: nothing is lost between reading and waiting. */
	r = sd_journal_get_fd(j->j);
	if (r < 0) {
		fprintf(stderr, "zrn-xmb-log: cannot follow the journal: %s\n",
			strerror(-r));
	}
	return true;
}

void journal_close(struct journal *j) {
	sd_journal_close(j->j);
	*j = (struct journal){0};
}

bool journal_restricted(void) {
	sd_id128_t id;
	char hex[SD_ID128_STRING_MAX];
	if (sd_id128_get_machine(&id) < 0) {
		return false;
	}
	sd_id128_to_string(id, hex);
	static const char *const root[] = {"/var/log/journal", "/run/log/journal"};
	for (int i = 0; i < 2; i++) {
		char path[128];
		snprintf(path, sizeof(path), "%s/%s/system.journal", root[i], hex);
		if (access(path, R_OK) && errno == EACCES) {
			return true;
		}
	}
	return false;
}

/* The value of a field, not terminated. */
static const char *field(sd_journal *j, const char *name, size_t *len) {
	const void *data;
	size_t n, skip = strlen(name) + 1;
	if (sd_journal_get_data(j, name, &data, &n) < 0 || n < skip) {
		return NULL;
	}
	*len = n - skip > FIELD_MAX ? FIELD_MAX : n - skip;
	return (const char *)data + skip;
}

struct entry {
	char id[64];
	int priority;
};

static bool wanted(sd_journal *j, struct entry *e, bool detailed) {
	size_t n;
	const char *v = field(j, "PRIORITY", &n);
	e->priority = v && n == 1 && *v >= '0' && *v <= '7' ? *v - '0' : 6;
	v = field(j, "SYSLOG_IDENTIFIER", &n);
	if (!v) {
		v = field(j, "_COMM", &n);
	}
	snprintf(e->id, sizeof(e->id), "%.*s", v ? n > 63 ? 63 : (int)n : 1,
		v ? v : "?");
	return log_wanted(e->id, e->priority, detailed);
}

static void remember(struct journal *j) {
	sd_journal_get_realtime_usec(j->j, &j->time);
	if (sd_journal_get_seqnum(j->j, &j->seq, &j->seq_id) < 0) {
		j->seq = 0;
	}
}

/* Has the current entry been read before? *gap: entries jumped over. */
static bool is_old(struct journal *j, long *gap) {
	uint64_t seq, time;
	sd_id128_t id;
	*gap = -1;
	if (j->seq && sd_journal_get_seqnum(j->j, &seq, &id) >= 0 &&
			sd_id128_equal(id, j->seq_id)) {
		*gap = seq > j->seq ? (long)(seq - j->seq - 1) : 0;
		return seq <= j->seq;
	}
	return sd_journal_get_realtime_usec(j->j, &time) >= 0 && time <= j->time;
}

/* The current entry, if it is wanted, goes to the batch. */
static void take(struct journal *j, struct batch *b, bool detailed) {
	struct entry e;
	remember(j);
	if (!wanted(j->j, &e, detailed)) {
		return;
	}
	size_t n;
	const char *msg = field(j->j, "MESSAGE", &n);
	if (!msg) {
		return;
	}
	char clock[16] = "";
	time_t t = j->time / 1000000;
	struct tm tm;
	if (localtime_r(&t, &tm)) {
		strftime(clock, sizeof(clock), "%H:%M:%S", &tm);
	}
	int max = detailed ? 30 : 10;
	uint32_t *rows = malloc((size_t)max * b->cols * sizeof(*rows));
	if (!rows) {
		return;
	}
	int count = text_entry(clock, log_source(e.id), msg, n, e.priority,
		b->cols, rows, max);
	for (int i = 0; i < count; i++) {
		batch_push(b, rows + (size_t)i * b->cols);
	}
	free(rows);
}

void journal_start(struct journal *j, struct batch *b, bool detailed) {
	struct entry e;
	int found = 0, r = 0;
	sd_journal_seek_tail(j->j);
	for (int i = 0; i < LOOK_BACK && found < b->cap; i++) {
		r = sd_journal_previous(j->j);
		if (r <= 0) {
			break;
		}
		found += wanted(j->j, &e, detailed);
	}
	if (r <= 0) { /* reached the beginning */
		sd_journal_seek_head(j->j);
		r = sd_journal_next(j->j);
	}
	for (; r > 0; r = sd_journal_next(j->j)) {
		take(j, b, detailed);
	}
	b->dropped = 0;
}

void journal_read(struct journal *j, struct batch *b, bool detailed,
		long *skipped) {
	uint64_t start = usec();
	*skipped = 0;
	for (int n = 1; sd_journal_next(j->j) > 0; n++) {
		take(j, b, detailed);
		if (n % 32 || usec() - start < BUDGET_USEC) {
			continue;
		}
		/* Too much: go to the end, and back by one screenful. */
		if (sd_journal_seek_tail(j->j) < 0 ||
				sd_journal_previous_skip(j->j, b->cap) <= 0) {
			return;
		}
		long gap;
		int r = 1;
		bool jumped = !is_old(j, &gap);
		while (r > 0 && is_old(j, &(long){0})) {
			r = sd_journal_next(j->j);
		}
		if (jumped) {
			*skipped = gap;
		}
		/* Only so many: more may be arriving all the time. */
		for (int i = 0; r > 0 && i < b->cap; i++) {
			take(j, b, detailed);
			r = i + 1 < b->cap ? sd_journal_next(j->j) : 0;
		}
		return;
	}
}
