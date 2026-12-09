/* Full-queue backpressure preserves every compressed reference picture.
 * A decoder reset must not turn a menu transition into an IDR/drop loop. */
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
typedef struct {session *s;int result;} producer;
static void *feed(void *ctx){producer *p=ctx;uint8_t batch[192];size_t n=wire(batch,SFT_H264,3,64);n+=wire(batch+n,SFT_AUDIO,9,64);p->result=sft_parser_feed_timed(&p->s->parser,batch,n,1000,packet,p->s);return NULL;}
int main(void){
    static session s={.lock=PTHREAD_MUTEX_INITIALIZER,.changed=PTHREAD_COND_INITIALIZER,.audio_lock=PTHREAD_MUTEX_INITIALIZER,.audio_changed=PTHREAD_COND_INITIALIZER};
    push(&s,SFT_H264|SFT_KEY,1);push(&s,SFT_H264,2);
    uint8_t *pinned=s.q[s.head].data;producer p={.s=&s};pthread_t thread;
    assert(!pthread_create(&thread,NULL,feed,&p));
    pthread_mutex_lock(&s.lock);
    while(!s.video_queue_waits)pthread_cond_wait(&s.changed,&s.lock);
    assert(s.count==QUEUE && pinned[0]==1 && s.q[s.head].h.sequence==1);
    assert(s.q[(s.head+1)%QUEUE].h.sequence==2 && !atomic_load(&s.need_key));
    /* Decoder consumes the head: producer resumes without discarding seq 2/3. */
    s.head=(s.head+1)%QUEUE;s.count--;pthread_cond_broadcast(&s.changed);pthread_mutex_unlock(&s.lock);
    pthread_join(thread,NULL);assert(!p.result && s.count==QUEUE);
    assert(s.q[s.head].h.sequence==2 && s.q[(s.head+1)%QUEUE].h.sequence==3);
    assert(s.audio==1 && s.pending.bytes==64 && !atomic_load(&s.need_key));
    /* A pending key picture must also preserve its valid prefix. */
    s.head=(s.head+1)%QUEUE;s.count--;push(&s,SFT_H264|SFT_KEY,4);
    assert(s.count==QUEUE && s.q[s.head].h.sequence==3 && s.q[(s.head+1)%QUEUE].h.sequence==4);
    assert(s.q[s.head].timing.usb_complete_ns==1000);
    /* Shutdown must wake/cancel a blocked parser without touching the queue. */
    assert(!pthread_create(&thread,NULL,feed,&p));pthread_mutex_lock(&s.lock);
    while(s.video_queue_waits<2)pthread_cond_wait(&s.changed,&s.lock);
    atomic_store(&s.stop,1);pthread_cond_broadcast(&s.changed);pthread_mutex_unlock(&s.lock);
    pthread_join(thread,NULL);assert(p.result && s.count==QUEUE && !atomic_load(&s.need_key));
    for(unsigned i=0;i<QUEUE;i++)free(s.q[i].data);
    sft_parser_destroy(&s.parser);return 0;
}
