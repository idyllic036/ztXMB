/* Child processes that answer line by line while they run. */
#ifndef ZRN_XMB_STREAM_H
#define ZRN_XMB_STREAM_H
#include <stdbool.h>

typedef struct Stream Stream;
typedef void (*StreamLine)(const char *line, void *user);
/* ok: it ended by itself with exit code 0. Called once, after the last line. */
typedef void (*StreamDone)(bool ok, void *user);

typedef enum {
    STREAM_PLAIN,     /* no stdin */
    STREAM_HOLD = 1,  /* stdin is a pipe that stays open as long as we live */
    STREAM_LOW = 2,   /* lowest CPU priority, disk only when nobody else wants it */
} StreamFlags;

/* input, if any, is written to stdin, which is then closed. NULL when the
 * program cannot be started; then no function is called. */
Stream *stream_start(const char *const *argv, StreamFlags flags, const char *input, StreamLine line,
                     StreamDone done, void *user);
void stream_term(Stream *s);   /* SIGTERM; the functions are still called */
void stream_drop(Stream *s);   /* SIGTERM, and nothing is called any more */
#endif
