/* Exercise the actual USB packet callback with a pinned decoder head and a
 * full video queue. Audio/status parsing must finish without any consumer. */
#define main unused_receiver_main
#include "../src/live.c"
#undef main
#include <assert.h>
static void put32(uint8_t *p,unsigned n){for(int i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static size_t wire(uint8_t *out,unsigned flags,unsigned seq,unsigned bytes){
    memset(out,0,32+bytes);memcpy(out,"SFTR",4);out[4]=2;out[6]=(uint8_t)flags;
    put32(out+8,flags&SFT_AUDIO?48000:1280);put32(out+12,flags&SFT_AUDIO?2:720);
    put32(out+20,bytes);put32(out+28,seq);memset(out+32,(int)seq,bytes);return 32+bytes;
}
static void push(session *s,unsigned flags,unsigned seq){uint8_t data[96];size_t n=wire(data,flags,seq,64);assert(!sft_parser_feed_timed(&s->parser,data,n,seq*100,packet,s));}
int main(void){
    static session s={.lock=PTHREAD_MUTEX_INITIALIZER,.changed=PTHREAD_COND_INITIALIZER,.audio_lock=PTHREAD_MUTEX_INITIALIZER,.audio_changed=PTHREAD_COND_INITIALIZER};
    push(&s,SFT_H264|SFT_KEY,1);s.video_busy=1;
    uint8_t *pinned=s.q[s.head].data;
    push(&s,SFT_H264,2);assert(s.count==2);
    /* Three packets in one completed USB read: overflow, audio, discarded P.
     * A blocking callback would hang here; no decoder thread exists. */
    uint8_t batch[288];size_t n=wire(batch,SFT_H264,3,64);
    n+=wire(batch+n,SFT_AUDIO,9,64);n+=wire(batch+n,SFT_H264,4,64);
    assert(!sft_parser_feed_timed(&s.parser,batch,n,1000,packet,&s));
    assert(s.audio==1 && s.audio_fifo.bytes==64 && s.pending.bytes==64);
    assert(s.video_queue_overflows==1 && s.video_dropped==2 && s.discard_until_key && atomic_load(&s.need_key));
    assert(s.count==2 && s.q[s.head].data==pinned && pinned[0]==1 && s.q[s.head].h.sequence==1);
    push(&s,SFT_H264|SFT_KEY,5);
    assert(s.count==2 && !s.discard_until_key && s.video_replaced==1);
    assert(pinned[0]==1 && s.q[(s.head+1)%QUEUE].h.sequence==5);
    /* Simulate decoder completion and preserve the new IDR's dependent P. */
    s.head=(s.head+1)%QUEUE;s.count--;s.video_busy=0;
    push(&s,SFT_H264,6);assert(s.count==2);
    assert(s.q[s.head].h.sequence==5 && s.q[(s.head+1)%QUEUE].h.sequence==6);
    /* With no pinned head, a fresh IDR may replace the entire pending chain. */
    push(&s,SFT_H264|SFT_KEY,7);assert(s.count==1 && s.q[s.head].h.sequence==7 && s.video_replaced==3);
    assert(s.q[s.head].timing.usb_first_ns==700 && s.q[s.head].timing.usb_complete_ns==700);
    assert(s.q[s.head].timing.enqueued_ns>=s.q[s.head].timing.assembled_ns);
    for(unsigned i=0;i<QUEUE;i++)free(s.q[i].data);
    sft_parser_destroy(&s.parser);
    return 0;
}
