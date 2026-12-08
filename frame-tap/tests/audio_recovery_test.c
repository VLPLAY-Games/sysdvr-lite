#include "audio.h"
#include "sft_pcm_fade.h"
#include <alsa/asoundlib.h>
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
static unsigned calls, accepted, captured;
static uint8_t output[1600];
void hdmi_audio_set_output(int active) {(void)active;}
int __wrap_snd_pcm_open(snd_pcm_t **p,const char *name,snd_pcm_stream_t stream,int mode) {
    (void)name;(void)stream;(void)mode;*p=(snd_pcm_t *)(uintptr_t)1;return 0;
}
int __wrap_snd_pcm_set_params(snd_pcm_t *p,snd_pcm_format_t f,snd_pcm_access_t a,unsigned c,unsigned r,int soft,unsigned latency) {
    (void)p;(void)f;(void)a;(void)c;(void)r;(void)soft;assert(latency==50000);return 0;
}
snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t *p,const void *data,snd_pcm_uframes_t frames) {
    (void)p;calls++;
    if(calls==1)return -EPIPE;
    if(calls==2)return -EAGAIN;
    snd_pcm_uframes_t n=calls==3 && frames>100?100:frames;
    assert(captured+n*4<=sizeof output);
    memcpy(output+captured,data,n*4);captured+=(unsigned)n*4;return (snd_pcm_sframes_t)n;
}
int __wrap_snd_pcm_wait(snd_pcm_t *p,int timeout) {(void)p;(void)timeout;return 1;}
int __wrap_snd_pcm_recover(snd_pcm_t *p,int error,int silent) {(void)p;(void)silent;assert(error==-EPIPE);return 0;}
int __wrap_snd_pcm_nonblock(snd_pcm_t *p,int mode) {(void)p;(void)mode;return 0;}
int __wrap_snd_pcm_drain(snd_pcm_t *p) {(void)p;return 0;}
int __wrap_snd_pcm_close(snd_pcm_t *p) {(void)p;return 0;}
static int done(void *ctx,size_t bytes) {(void)ctx;accepted+=(unsigned)bytes;return 0;}
static int cancelled(void *ctx,size_t bytes) {(void)ctx;assert(bytes==0);return 1;}
int main(void) {
    uint8_t data[1600], expected[1600];
    for(unsigned i=0;i<sizeof data;i+=2){data[i]=0xc0;data[i+1]=0x5d;}
    memcpy(expected,data,sizeof data);unsigned fade=0;sft_pcm_fade_in(expected,sizeof expected,&fade);
    void *audio=audio_open("test");assert(audio);
    assert(audio_submit(audio,data,sizeof data,done,0)==0);
    assert(accepted==sizeof data && captured==sizeof data);
    assert(!memcmp(output,expected,sizeof output));
    unsigned before=calls;
    assert(audio_submit(audio,data,sizeof data,cancelled,0)==-2);
    assert(calls==before);
    audio_close(audio);
    calls=accepted=captured=0;
    audio=audio_open("test");assert(audio);
    for(unsigned i=0;i<5;i++)assert(audio_submit(audio,data+i*320,320,done,0)==0);
    assert(accepted==sizeof data && captured==sizeof data);
    assert(!memcmp(output,expected,sizeof output)); /* fade spans small packets */
    audio_close(audio);return 0;
}
