/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_PCM_PENDING_H
#define SFT_PCM_PENDING_H
#include <stddef.h>
#include "sft_pcm_fifo.h"
#define SFT_PCM_PENDING_MAX 19200u /* 100ms of PCM48k stereo s16 */
typedef struct { size_t bytes; unsigned generation; int menu; } sft_pcm_pending;
static inline size_t sft_pcm_limit(const sft_pcm_pending *p) {
    return p->menu?SFT_PCM_MENU_MAX:SFT_PCM_PENDING_MAX;
}
static inline int sft_pcm_can_add(const sft_pcm_pending *p,size_t bytes) {
    size_t limit=sft_pcm_limit(p);
    return p->bytes<=limit && bytes<=limit-p->bytes;
}
static inline int sft_pcm_add(sft_pcm_pending *p,size_t bytes) {
    if(!sft_pcm_can_add(p,bytes))return -1;
    p->bytes+=bytes;return 0;
}
static inline int sft_pcm_accepted(sft_pcm_pending *p,size_t bytes) {
    if(bytes>p->bytes)return -1;
    p->bytes-=bytes;return 0;
}
/* A long source pause invalidates the previous playback timeline. */
static inline int sft_pcm_restart_needed(double gap_ms) { return gap_ms>=150.0; }
static inline size_t sft_pcm_resume_skip(double gap_ms,size_t bytes) {
    return (sft_pcm_restart_needed(gap_ms) || bytes>SFT_PCM_PENDING_MAX) && bytes>8192 ? bytes-8192 : 0;
}
static inline int sft_pcm_needs_reanchor(const sft_pcm_pending *p,double gap_ms,size_t incoming) {
    return (!p->menu && sft_pcm_restart_needed(gap_ms)) || !sft_pcm_can_add(p,incoming);
}
static inline void sft_pcm_reanchor(sft_pcm_pending *p) { p->bytes=0;p->generation++; }
static inline int sft_pcm_accepted_generation(sft_pcm_pending *p,unsigned generation,size_t bytes) {
    if(generation!=p->generation)return 1; /* obsolete in-flight write */
    return sft_pcm_accepted(p,bytes);
}
#endif
