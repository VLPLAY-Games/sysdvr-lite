/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_PCM_FIFO_H
#define SFT_PCM_FIFO_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define SFT_PCM_MENU_MAX 192000u /* bounded emergency ceiling, not a prefill target */
typedef struct { uint8_t data[SFT_PCM_MENU_MAX]; size_t head,bytes; } sft_pcm_fifo;
static inline void sft_pcm_fifo_clear(sft_pcm_fifo *q) { q->head=q->bytes=0; }
static inline int sft_pcm_fifo_push(sft_pcm_fifo *q,const uint8_t *data,size_t bytes) {
    if(bytes>SFT_PCM_MENU_MAX-q->bytes || bytes%4)return -1;
    size_t at=(q->head+q->bytes)%SFT_PCM_MENU_MAX;
    size_t first=SFT_PCM_MENU_MAX-at;if(first>bytes)first=bytes;
    memcpy(q->data+at,data,first);memcpy(q->data,data+first,bytes-first);
    q->bytes+=bytes;return 0;
}
static inline size_t sft_pcm_fifo_pop(sft_pcm_fifo *q,uint8_t *out,size_t max_bytes) {
    size_t bytes=q->bytes<max_bytes?q->bytes:max_bytes;
    bytes-=bytes%4;
    size_t first=SFT_PCM_MENU_MAX-q->head;if(first>bytes)first=bytes;
    memcpy(out,q->data+q->head,first);memcpy(out+first,q->data,bytes-first);
    q->head=(q->head+bytes)%SFT_PCM_MENU_MAX;q->bytes-=bytes;return bytes;
}
#endif
