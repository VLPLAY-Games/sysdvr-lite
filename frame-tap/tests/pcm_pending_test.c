/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sft_pcm_pending.h"
#include "sft_pcm_fade.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    sft_pcm_pending p={0};
    /* A 64ms packet remains owned by the worker while ALSA accepts portions.
     * Two subsequent 21.3ms packets must not count those accepted bytes again. */
    assert(!sft_pcm_add(&p,12288));
    assert(!sft_pcm_accepted(&p,8192));
    assert(!sft_pcm_add(&p,4096));
    assert(!sft_pcm_add(&p,4096));
    assert(p.bytes==12288);
    assert(!sft_pcm_accepted(&p,4096)); /* current packet finishes */
    assert(p.bytes==8192);           /* next two packets are still pending */
    assert(!sft_pcm_accepted(&p,8192));
    assert(!p.bytes);
    assert(!sft_pcm_add(&p,SFT_PCM_PENDING_MAX));
    assert(sft_pcm_add(&p,4)<0 && p.bytes==SFT_PCM_PENDING_MAX);
    assert(sft_pcm_add(&p,(size_t)-1)<0);
    assert(sft_pcm_accepted(&p,SFT_PCM_PENDING_MAX+4)<0);
    assert(!sft_pcm_accepted(&p,SFT_PCM_PENDING_MAX));
    assert(!sft_pcm_add(&p,12288));unsigned old=p.generation;
    sft_pcm_reanchor(&p);assert(!p.bytes && p.generation!=old);
    assert(!sft_pcm_add(&p,8192));
    assert(sft_pcm_accepted_generation(&p,old,4096)==1 && p.bytes==8192);
    assert(!sft_pcm_accepted_generation(&p,p.generation,8192));assert(!p.bytes);
    assert(sft_pcm_resume_skip(245.943,32768)==24576);
    assert(sft_pcm_resume_skip(90.467,32768)==24576); /* second legal large packet */
    assert(sft_pcm_needs_reanchor(&p,90.467,32768));
    assert(!sft_pcm_needs_reanchor(&p,33,8192));
    assert(!sft_pcm_add(&p,16384));
    assert(sft_pcm_needs_reanchor(&p,33,8192));
    sft_pcm_reanchor(&p);
    assert(sft_pcm_resume_skip(246,4096)==0);
    assert(!sft_pcm_restart_needed(149.999));assert(sft_pcm_restart_needed(150));
    p.menu=1;
    assert(!sft_pcm_needs_reanchor(&p,247,32768));
    assert(!sft_pcm_add(&p,32768));assert(!sft_pcm_add(&p,32768));
    assert(p.bytes==65536);
    sft_pcm_reanchor(&p);p.menu=0;
    assert(sft_pcm_needs_reanchor(&p,90,32768));
    assert(sft_pcm_limit(&p)==19200);
    sft_pcm_fifo fifo={0};uint8_t block[65536],out[8192];
    for(unsigned i=0;i<2;i++){for(unsigned j=0;j<sizeof block;j++)block[j]=(uint8_t)(i+1);assert(!sft_pcm_fifo_push(&fifo,block,sizeof block));}
    assert(sft_pcm_fifo_pop(&fifo,out,sizeof out)==sizeof out);
    for(unsigned j=0;j<sizeof out;j++)assert(out[j]==1);
    for(unsigned j=0;j<sizeof block;j++)block[j]=3;
    assert(!sft_pcm_fifo_push(&fifo,block,sizeof block));
    size_t consumed=8192;
    while(fifo.bytes){size_t n=sft_pcm_fifo_pop(&fifo,out,sizeof out);for(size_t j=0;j<n;j++)assert(out[j]==(uint8_t)((consumed+j)/65536+1));consumed+=n;}
    assert(consumed==3*65536);
    uint8_t samples[(SFT_FADE_FRAMES+1)*4];
    for(unsigned i=0;i<SFT_FADE_FRAMES+1;i++) {
        samples[i*4]=0x10;samples[i*4+1]=0x27; /* +10000 */
        samples[i*4+2]=0xf0;samples[i*4+3]=0xd8; /* -10000 */
    }
    unsigned position=0;
    sft_pcm_fade_in(samples,120*4,&position);assert(position==120);
    sft_pcm_fade_in(samples+120*4,121*4,&position);assert(position==240);
    assert((int16_t)(samples[0]|samples[1]<<8)==41);
    assert((int16_t)(samples[2]|samples[3]<<8)==-41);
    assert(samples[240*4]==0x10 && samples[240*4+1]==0x27);
    puts("PCM pending accounting passed");return 0;
}
