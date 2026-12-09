/* Include the actual worker; unused USB/video entry points are link-time GC'd. */
#define main unused_receiver_main
#include "../src/live.c"
#undef main
#include <assert.h>
static session *current;
static atomic_int calls;
static int fail_restart;
void *audio_open(const char *name){(void)name;return current;}
int audio_restart(void *h){assert(h==current);return fail_restart?-1:0;}
int audio_submit(void *h,const uint8_t *data,size_t bytes,audio_accepted_cb cb,void *ctx){
    assert(h==current);(void)data;
    int call=atomic_fetch_add(&calls,1);
    if(!call)return -1; /* unplugged HDMI audio */
    assert(!cb(ctx,bytes));atomic_store(&current->stop,1);return 0;
}
int64_t audio_delay_us(void *h){(void)h;return 0;}
void audio_close(void *h){(void)h;}
static void enqueue(session *s){uint8_t pcm[64]={0};pthread_mutex_lock(&s->audio_lock);assert(!sft_pcm_fifo_push(&s->audio_fifo,pcm,sizeof pcm));assert(!sft_pcm_add(&s->pending,sizeof pcm));pthread_cond_signal(&s->audio_changed);pthread_mutex_unlock(&s->audio_lock);}
int main(void){
    static session s;current=&s;
    pthread_mutex_init(&s.audio_lock,0);pthread_cond_init(&s.audio_changed,0);
    enqueue(&s);pthread_t thread;assert(!pthread_create(&thread,0,audio_thread,&s));
    /* Wait until the failure has been accounted, then simulate fresh PCM. */
    for(unsigned i=0;;i++){
        pthread_mutex_lock(&s.audio_lock);int reset=s.pending.generation==1;
        pthread_mutex_unlock(&s.audio_lock);if(reset)break;
        assert(i<2000);struct timespec delay={0,1000000};nanosleep(&delay,0);
    }
    assert(!atomic_load(&s.failed));assert(!atomic_load(&s.stop));
    assert(s.pending.bytes==0 && s.audio_fifo.bytes==0 && s.stale_audio_bytes==64);
    /* Missing output on generation restart must also preserve video. */
    fail_restart=1;enqueue(&s);
    for(unsigned i=0;;i++){
        pthread_mutex_lock(&s.audio_lock);int reset=s.pending.generation==2;
        pthread_mutex_unlock(&s.audio_lock);if(reset)break;
        assert(i<2000);struct timespec delay={0,1000000};nanosleep(&delay,0);
    }
    assert(!atomic_load(&s.failed));assert(!atomic_load(&s.stop));
    fail_restart=0;enqueue(&s);assert(!pthread_join(thread,0));
    assert(atomic_load(&calls)==2 && !atomic_load(&s.failed));
    assert(s.pending.bytes==0 && s.audio_fifo.bytes==0);
    return 0;
}
