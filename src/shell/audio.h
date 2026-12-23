/* Menu sounds and the start-up chime through PipeWire. Everything here
 * returns at once; the sound server is only touched from its own thread. */
#ifndef ZRN_XMB_AUDIO_H
#define ZRN_XMB_AUDIO_H
#include <stdbool.h>

typedef enum { SND_CURSOR, SND_CATEGORY, SND_DECIDE, SND_CANCEL, SND_OPTION, SND_BOOT, SND_COUNT } Sound;

void audio_init(bool enabled);   /* false: never connects (tests) */
void audio_set_muted(bool muted);
void audio_play(Sound s);
bool audio_ready(void);          /* the server has accepted the stream */
float audio_boot_length(void);   /* seconds; 0 until the file is read */
void audio_boot_stop(float fade_s);
void audio_shutdown(void);
#endif
