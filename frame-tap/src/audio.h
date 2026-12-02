#ifndef AUDIO_H
#define AUDIO_H
#include <stddef.h>
#include <stdint.h>
/* 48 kHz stereo s16le. Returns NULL if built without ALSA / device missing */
void *audio_open(const char *device);
void  audio_write(void *a, const uint8_t *pcm, size_t bytes);
typedef int (*audio_accepted_cb)(void *ctx,size_t bytes);
/* Report only bytes actually accepted by ALSA; <0 on failed submission. */
int audio_restart(void *a);
int audio_submit(void *a,const uint8_t *pcm,size_t bytes,audio_accepted_cb cb,void *ctx);
int64_t audio_delay_us(void *a);              /* queued audio; -1 if the playback clock is unavailable */
void  audio_silence(void *a, int64_t us);     /* delay the audio by inserting silence */
void  audio_close(void *a);
#endif
