/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_PCM_FADE_H
#define SFT_PCM_FADE_H
#include <stdint.h>
#include <stddef.h>
#define SFT_FADE_FRAMES 240u /* 5ms at48kHz; no buffering/delay added */
static inline void sft_pcm_fade_in(uint8_t *pcm,size_t bytes,unsigned *position) {
    for(size_t frame=0;frame<bytes/4 && *position<SFT_FADE_FRAMES;frame++) {
        unsigned gain=++*position;
        for(unsigned channel=0;channel<2;channel++) {
            uint8_t *p=pcm+frame*4+channel*2;
            int sample=(int16_t)((unsigned)p[0]|(unsigned)p[1]<<8);
            int16_t faded=(int16_t)(sample*(int)gain/(int)SFT_FADE_FRAMES);
            p[0]=(uint8_t)faded;p[1]=(uint8_t)((uint16_t)faded>>8);
        }
    }
}
#endif
