/* Follows the systemd journal of this boot. */
#ifndef ZRN_LOG_JOURNAL_H
#define ZRN_LOG_JOURNAL_H

#include <stdbool.h>
#include <stdint.h>
#include <systemd/sd-id128.h>
#include <systemd/sd-journal.h>

#include "logic.h"

struct journal {
	sd_journal *j;
	uint64_t seq, time; /* last entry read */
	sd_id128_t seq_id;
};

bool journal_open(struct journal *j);
void journal_close(struct journal *j);
/* True if system messages exist that this user may not read. */
bool journal_restricted(void);
/* The last screenful of this boot. */
void journal_start(struct journal *j, struct batch *b, bool detailed);
/* Everything new. If that takes too long, jumps to the end and counts what it
 * jumped over in *skipped (-1: number unknown). */
void journal_read(struct journal *j, struct batch *b, bool detailed,
	long *skipped);

#endif
