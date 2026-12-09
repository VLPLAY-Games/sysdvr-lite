/* SPDX-License-Identifier: GPL-2.0-or-later
 * Frame Tap USB receiver and continuous systemd display worker. */
#define _POSIX_C_SOURCE 200809L
#include "sft_proto.h"
#include "decoder.h"
#include "sink.h"
#include "sink_parallel.h"
#include "audio.h"
#include "sft_pcm_pending.h"
#include "sft_pcm_fade.h"
#include "status_led.h"
#include "hdmi_audio.h"
#include "dock_notify.h"
#include <libusb.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static volatile sig_atomic_t interrupted, interrupt_sender;
static atomic_int serialize_renderer;
_Static_assert(ATOMIC_INT_LOCK_FREE==2,"signal toggle needs lock-free atomic int");
static void on_signal(int n, siginfo_t *info, void *ctx) { (void)ctx; if(n==SIGUSR1)atomic_fetch_xor_explicit(&serialize_renderer,1,memory_order_relaxed);else if(n==SIGUSR2)sink_drm_toggle_nv12();else { interrupted=n;interrupt_sender=info?info->si_pid:0; } }
static uint64_t monotonic_ns(void) { struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
#define QUEUE 2
typedef struct { sft_header h; uint8_t *data; size_t cap; uint64_t recv_ns; sft_frame_timing timing; } item;
typedef struct {
    pthread_mutex_t lock; pthread_cond_t changed;
    item q[QUEUE]; unsigned head,count;
    int video_busy, discard_until_key;
    unsigned video_queue_overflows, video_dropped, video_replaced;
    sft_parser parser;
    int initialized, parallel; atomic_int stop,failed;
    pthread_mutex_t audio_lock; pthread_cond_t audio_changed;
    sft_pcm_fifo audio_fifo; sft_pcm_pending pending;
    int audio_source;
    unsigned audio_overflows,audio_reanchors; uint64_t stale_audio_bytes;
    double last_audio_arrival, audio_write_start, last_audio_write_ms, max_audio_write_ms;
    double max_video_ms;
    struct { double at, gap; unsigned seq, bytes, queued; } audio_trace[16];
    unsigned trace_count;
    unsigned frames,audio,decoded,skipped_present; sink *screen; decoder *dec;
    int timing_enabled; unsigned timing_count;
    struct { double at; unsigned seq,bytes,pending; } timing[8192];
    sft_header current; uint64_t current_recv_ns; sft_frame_timing current_timing; atomic_int need_key;
    _Atomic double last_video_arrival;
    atomic_uint status_reason;
    atomic_int metadata_known, renew_metadata;
} session;
static void decoded(void *ctx,const frame *f) {
    session *s=ctx;
    uint64_t decoded_ns=monotonic_ns();
    if(s->current.width>(unsigned)f->width || s->current.height>(unsigned)f->height ||
       f->width>1920 || f->height>1088) { atomic_store(&s->failed,1); atomic_store(&s->stop,1); return; }
    s->decoded++;
    /* Every queued AU is decoded to preserve reference pictures. If a newer AU is
     * already waiting, catch up without blocking USB on an obsolete scanout. */
    pthread_mutex_lock(&s->lock);
    int newer_waiting=s->count>1;
    pthread_mutex_unlock(&s->lock);
    if(newer_waiting){s->skipped_present++;return;}
    frame visible=*f;
    visible.recv_ns=s->current_recv_ns;
    visible.timing=s->current_timing;visible.timing.decoded_ns=decoded_ns;
    visible.visible_width=(int)s->current.width;visible.visible_height=(int)s->current.height;
    if(s->parallel)sink_parallel_set_serialized(s->screen,atomic_load_explicit(&serialize_renderer,memory_order_relaxed));
    s->screen->show(s->screen,&visible);
    if(!s->screen->video_ready(s->screen)){atomic_store(&s->failed,1);atomic_store(&s->stop,1);return;}
    s->frames++;
}
static void *video_thread(void *ctx) {
    session *s=ctx;
    s->screen=s->parallel?sink_parallel_drm_new(NULL,1920,1080,1):sink_drm_new(NULL,1920,1080,1);
    decoder_opts opts={.device="/dev/video0"};
    if(s->screen && s->screen->warmup)s->screen->warmup(s->screen);
    s->dec=decoder_v4l2_new(&opts);
    if(!s->screen || !s->dec || !s->screen->video_ready(s->screen)) { atomic_store(&s->failed,1); atomic_store(&s->stop,1); }
    if(s->dec){s->dec->cb=decoded;s->dec->cb_ctx=s;}
    if(!atomic_load(&s->failed))dock_notify_ready();
    pthread_mutex_lock(&s->lock); s->initialized=1; pthread_cond_broadcast(&s->changed); pthread_mutex_unlock(&s->lock);
    double startup=now();
    int ready=0,have_last=0,waiting=0; uint32_t last_sequence=0; unsigned w=0,h=0;
    double stats_start=0;unsigned stats_decoded=0,stats_shown=0;
    const int latency_stats=getenv("SYSDVR_LATENCY")!=NULL;
    uint64_t previous_arrival=0;
    double arrival_max_ms=0,queue_max_ms=0;
    unsigned arrival_intervals=0,arrival_gaps=0;
    while(!atomic_load(&s->stop)) {
        pthread_mutex_lock(&s->lock);
        while(!s->count && !atomic_load(&s->stop)) {
            struct timespec until;clock_gettime(CLOCK_REALTIME,&until);until.tv_nsec+=500000000;
            if(until.tv_nsec>=1000000000){until.tv_nsec-=1000000000;until.tv_sec++;}
            pthread_cond_timedwait(&s->changed,&s->lock,&until);
            if(!s->count && !atomic_load(&s->stop)) {
                pthread_mutex_unlock(&s->lock);
                double last=atomic_load(&s->last_video_arrival);
                if(last ? now()-last>1.5 : now()-startup>3.0) {
                    unsigned reason=atomic_load(&s->status_reason);
                    status_led_waiting();
                    s->screen->waiting(s->screen,"v4l2","plughw:CARD=HDMI,DEV=0",reason==10?2:3);
                    waiting=1;
                }
                pthread_mutex_lock(&s->lock);
            }
        }
        if(atomic_load(&s->stop)){pthread_mutex_unlock(&s->lock);break;}
        item *p=&s->q[s->head];
        s->video_busy=1;p->timing.dequeued_ns=monotonic_ns();
        pthread_mutex_unlock(&s->lock);
        if(waiting){s->screen->resume(s->screen);waiting=0;}
        int restart=(have_last && p->h.sequence!=last_sequence+1) || (w && (w!=p->h.width || h!=p->h.height));
        if(restart){previous_arrival=0;arrival_max_ms=queue_max_ms=0;arrival_intervals=arrival_gaps=0;}
        if(restart)ready=0;
        if(!ready && !(p->h.flags&SFT_KEY))atomic_store(&s->need_key,1);
        if(!ready && (p->h.flags&SFT_KEY)) {
            stats_start=now();stats_decoded=s->decoded;stats_shown=s->frames;
            s->screen->reset_video(s->screen);
            if(s->dec){s->dec->close(s->dec);free(s->dec);}
            s->dec=decoder_v4l2_new(&opts);
            if(!s->dec){atomic_store(&s->failed,1);atomic_store(&s->stop,1);}
            else{s->dec->cb=decoded;s->dec->cb_ctx=s;ready=1;}
            fprintf(stderr,"video session: visible %ux%u, IDR %u\n",p->h.width,p->h.height,p->h.sequence);
        }
        w=p->h.width;h=p->h.height;last_sequence=p->h.sequence;have_last=1;s->current=p->h;s->current_recv_ns=p->recv_ns;
        double video_start=now();
        if(latency_stats) {
            /* Packet timestamps are taken by the USB reader. Compare them with
             * display cadence to distinguish upstream gaps from dock backlog.
             * This is not the Switch capture or encoder timestamp. */
            if(previous_arrival && p->recv_ns>previous_arrival) {
                double gap_ms=(p->recv_ns-previous_arrival)/1e6;
                if(gap_ms>arrival_max_ms)arrival_max_ms=gap_ms;
                arrival_intervals++;if(gap_ms>42)arrival_gaps++;
            }
            previous_arrival=p->recv_ns;
            double queue_ms=video_start*1000-p->recv_ns/1e6;
            if(queue_ms>queue_max_ms)queue_max_ms=queue_ms;
        }
        p->timing.decode_start_ns=monotonic_ns();s->current_timing=p->timing;
        if(ready && s->dec->decode(s->dec,p->data,p->h.length,p->h.sequence)) {
            atomic_store(&s->failed,1);atomic_store(&s->stop,1);
        }
        double video_end=now(),video_ms=(video_end-video_start)*1000;
        if(stats_start && video_end-stats_start>=10) {
            fprintf(stderr,"video interval: %ux%u decoded=%u submitted=%u seconds=%.3f fps=%.2f\n",w,h,
                    s->decoded-stats_decoded,s->frames-stats_shown,video_end-stats_start,
                    (s->decoded-stats_decoded)/(video_end-stats_start));
            if(latency_stats) {
                fprintf(stderr,"video input cadence: max_interval_ms=%.3f gaps_over_42ms=%u/%u queue_before_decode_max_ms=%.3f\n",
                        arrival_max_ms,arrival_gaps,arrival_intervals,queue_max_ms);
                arrival_max_ms=queue_max_ms=0;arrival_intervals=arrival_gaps=0;
            }
            pthread_mutex_lock(&s->lock);
            unsigned overflows=s->video_queue_overflows,dropped=s->video_dropped,replaced=s->video_replaced;
            pthread_mutex_unlock(&s->lock);
            fprintf(stderr,"video ingress: queue_overflows=%u dropped_until_IDR=%u replaced_by_IDR=%u capacity=%u\n",
                    overflows,dropped,replaced,QUEUE);
            stats_start=video_end;stats_decoded=s->decoded;stats_shown=s->frames;
        }
        if(video_ms>s->max_video_ms)s->max_video_ms=video_ms;
        pthread_mutex_lock(&s->lock);s->head=(s->head+1)%QUEUE;s->count--;s->video_busy=0;pthread_cond_broadcast(&s->changed);pthread_mutex_unlock(&s->lock);
    }
    if(s->screen){s->screen->close(s->screen);free(s->screen);}
    if(s->dec){s->dec->close(s->dec);free(s->dec);}
    return NULL;
}
typedef struct { session *s; unsigned generation; } audio_submission;
static int pcm_accepted(void *ctx,size_t bytes) {
    audio_submission *submission=ctx;session *s=submission->s;
    pthread_mutex_lock(&s->audio_lock);
    int result=sft_pcm_accepted_generation(&s->pending,submission->generation,bytes);
    if(result<0){atomic_store(&s->failed,1);atomic_store(&s->stop,1);}
    if(atomic_load(&s->stop))result=1;
    pthread_mutex_unlock(&s->audio_lock);
    return result;
}
static void *audio_thread(void *ctx) {
    session *s=ctx;
    void *out=audio_open("plughw:CARD=HDMI,DEV=0");
    if(!out){atomic_store(&s->failed,1);atomic_store(&s->stop,1);return NULL;}
    uint8_t work[8192];unsigned playback_generation=0,fade_position=SFT_FADE_FRAMES;
    while(!atomic_load(&s->stop)) {
        pthread_mutex_lock(&s->audio_lock);
        while(!s->audio_fifo.bytes && !atomic_load(&s->stop))pthread_cond_wait(&s->audio_changed,&s->audio_lock);
        if(atomic_load(&s->stop)){pthread_mutex_unlock(&s->audio_lock);break;}
        size_t bytes=sft_pcm_fifo_pop(&s->audio_fifo,work,sizeof work);
        audio_submission submission={s,s->pending.generation};
        s->audio_write_start=now();
        pthread_mutex_unlock(&s->audio_lock);
        int submitted=0;
        if(playback_generation!=submission.generation) {
            if(audio_restart(out)<0)submitted=-1;
            playback_generation=submission.generation;fade_position=0;
        }
        sft_pcm_fade_in(work,bytes,&fade_position);
        if(!submitted)submitted=audio_submit(out,work,bytes,pcm_accepted,&submission);
        pthread_mutex_lock(&s->audio_lock);
        if(submitted==-1 && submission.generation==s->pending.generation) {
            /* Lost output invalidates queued PCM, never the video session.
             * A newer source generation belongs to the reader; leave it intact. */
            s->stale_audio_bytes+=s->pending.bytes;
            sft_pcm_reanchor(&s->pending);sft_pcm_fifo_clear(&s->audio_fifo);
            s->audio_reanchors++;fade_position=0;
        }
        s->last_audio_write_ms=(now()-s->audio_write_start)*1000;
        if(s->last_audio_write_ms>s->max_audio_write_ms)s->max_audio_write_ms=s->last_audio_write_ms;
        s->audio_write_start=0;
        pthread_mutex_unlock(&s->audio_lock);
    }
    fprintf(stderr,"audio: final ALSA delay=%lld us\n",(long long)audio_delay_us(out));
    audio_close(out);return NULL;
}
static int audio_packet(session *s,const sft_header *h,const uint8_t *data) {
    pthread_mutex_lock(&s->audio_lock);
    double arrival=now(); unsigned trace=s->trace_count++%16;
    s->audio_trace[trace].at=arrival;
    s->audio_trace[trace].gap=s->last_audio_arrival ? (arrival-s->last_audio_arrival)*1000 : 0;
    s->audio_trace[trace].seq=h->sequence;s->audio_trace[trace].bytes=h->length;
    s->audio_trace[trace].queued=(unsigned)s->pending.bytes;
    s->last_audio_arrival=arrival;
    sft_header resumed_header=*h;
    double gap=s->audio_trace[trace].gap;
    /* Never infer a menu from packet size, resolution, FPS or a pause. */
    int source=(h->flags&SFT_SOURCE_KNOWN)?((h->flags&SFT_SOURCE_MENU)?2:1):0;
    if(source!=s->audio_source) {
        s->stale_audio_bytes+=s->pending.bytes;
        sft_pcm_reanchor(&s->pending);sft_pcm_fifo_clear(&s->audio_fifo);
        s->pending.menu=source==2;s->audio_source=source;s->audio_reanchors++;
        fprintf(stderr,"audio source: %s, pending_limit=%zu, ALSA unchanged\n",source==2?"explicit menu":source==1?"explicit game":"stock/unknown",sft_pcm_limit(&s->pending));
    }
    if(sft_pcm_needs_reanchor(&s->pending,gap,h->length)) {
        s->stale_audio_bytes+=s->pending.bytes;
        sft_pcm_reanchor(&s->pending);sft_pcm_fifo_clear(&s->audio_fifo);s->audio_reanchors++;
        size_t skip=s->pending.menu?0:sft_pcm_resume_skip(150.0,h->length);
        data+=skip;resumed_header.length-=(uint32_t)skip;s->stale_audio_bytes+=skip;h=&resumed_header;
        fprintf(stderr,"audio: emergency timeline gap_ms=%.3f resume_bytes=%u skipped_stale_prefix=%zu\n",gap,h->length,skip);
    }
    if(s->timing_enabled && s->timing_count<8192) {
        unsigned k=s->timing_count++;
        s->timing[k].at=arrival;s->timing[k].seq=h->sequence;s->timing[k].bytes=s->audio_trace[trace].bytes;
        s->timing[k].pending=(unsigned)s->pending.bytes;
    }
    /* Counts only bytes not yet accepted by ALSA, including the unsubmitted
     * remainder of the active packet. The ALSA buffer/100ms ceiling are unchanged. */
    if(!sft_pcm_can_add(&s->pending,h->length)) {
        s->audio_overflows++;
        fprintf(stderr,"audio queue exceeded 100ms diagnostic limit: queued=%zu count=%u incoming=%u seq=%u write_active_ms=%.3f last_write_ms=%.3f\n",
                s->pending.bytes,(unsigned)s->audio_fifo.bytes,h->length,h->sequence,s->audio_write_start?(arrival-s->audio_write_start)*1000:0,s->last_audio_write_ms);
        unsigned entries=s->trace_count<16?s->trace_count:16;
        for(unsigned k=0;k<entries;k++) {
            unsigned j=(s->trace_count-entries+k)%16;
            fprintf(stderr,"audio trace: t=%.6f gap_ms=%.3f seq=%u bytes=%u queued_before=%u\n",s->audio_trace[j].at,s->audio_trace[j].gap,s->audio_trace[j].seq,s->audio_trace[j].bytes,s->audio_trace[j].queued);
        }
        pthread_mutex_unlock(&s->audio_lock);return -1;
    }
    if(sft_pcm_fifo_push(&s->audio_fifo,data,h->length) || sft_pcm_add(&s->pending,h->length)) {
        pthread_mutex_unlock(&s->audio_lock);return -1;
    }
    pthread_cond_signal(&s->audio_changed);pthread_mutex_unlock(&s->audio_lock);return 0;
}
static int packet(void *ctx,const sft_header *h,const uint8_t *data) {
    uint64_t assembled_ns=monotonic_ns();
    session *s=ctx;
    if(h->flags&SFT_STATUS){
        if(h->length>=192) {
            unsigned reason=(unsigned)data[4]|(unsigned)data[5]<<8|(unsigned)data[6]<<16|(unsigned)data[7]<<24;
            atomic_store(&s->status_reason,reason);
            if(reason==10)atomic_store(&s->renew_metadata,1);
            fprintf(stderr,"console status %u: %.*s | %.*s\n",reason,64,(const char *)data+8,120,(const char *)data+72);
        } else fprintf(stderr,"console status (%u bytes)\n",h->length);
        return 0;
    }
    if(h->flags&(SFT_AUDIO|SFT_H264)) {
        int known=!!(h->flags&SFT_SOURCE_KNOWN);
        if(!known && atomic_exchange(&s->metadata_known,0))atomic_store(&s->renew_metadata,1);
        if(known)atomic_store(&s->metadata_known,1);
    }
    if(h->flags&SFT_AUDIO){s->audio++;return audio_packet(s,h,data);}
    if(!(h->flags&SFT_H264))return 0;
    atomic_store(&s->last_video_arrival,now());
    /* No SFTC is advertised yet; stock module performs dynamic crops itself. */
    if(h->flags&SFT_CROP) { fprintf(stderr,"unexpected viewer-side crop\n");return -1; }
    sft_frame_timing timing={.usb_first_ns=s->parser.usb_first_ns,
        .usb_complete_ns=s->parser.usb_complete_ns,.assembled_ns=assembled_ns,.sequence=h->sequence};
    uint64_t recv_ns=timing.usb_complete_ns?timing.usb_complete_ns:assembled_ns;
    pthread_mutex_lock(&s->lock);
    if(atomic_load(&s->stop)||interrupted){pthread_mutex_unlock(&s->lock);return -1;}
    int key=!!(h->flags&SFT_KEY);
    if(s->discard_until_key && !key){s->video_dropped++;pthread_mutex_unlock(&s->lock);return 0;}
    if(s->count==QUEUE) {
        s->video_queue_overflows++;
        if(!key) {
            /* Keep the valid queued prefix; never decode through a missing
             * reference picture. Audio/status packets keep flowing immediately. */
            s->video_dropped++;s->discard_until_key=1;atomic_store(&s->need_key,1);
            pthread_mutex_unlock(&s->lock);return 0;
        }
        /* Only an IDR may supersede queued compressed pictures. The head
         * remains pinned until the decoder returns; never overwrite it. */
        unsigned keep=s->video_busy?1u:0u;
        s->video_replaced+=s->count-keep;s->count=keep;
    }
    if(key)s->discard_until_key=0;
    item *p=&s->q[(s->head+s->count)%QUEUE];
    if(p->cap<h->length){uint8_t *next=realloc(p->data,h->length);if(!next){pthread_mutex_unlock(&s->lock);return -1;}p->data=next;p->cap=h->length;}
    p->h=*h;p->recv_ns=recv_ns;memcpy(p->data,data,h->length);
    timing.enqueued_ns=monotonic_ns();p->timing=timing;s->count++;pthread_cond_broadcast(&s->changed);pthread_mutex_unlock(&s->lock);return 0;
}
int main(int argc,char **argv) {
    double seconds=30;
    int continuous=argc==2 && !strcmp(argv[1],"--continuous");
    if(argc==2 && !continuous){char *end;seconds=strtod(argv[1],&end);if(*end||!(seconds>0 && seconds<=3600))return 2;}
    else if(argc!=1 && !continuous){fprintf(stderr,"usage: %s [seconds | --continuous]\n",argv[0]);return 2;}
    struct sigaction action={.sa_sigaction=on_signal,.sa_flags=SA_RESTART|SA_SIGINFO};
    sigemptyset(&action.sa_mask);
    if(sigaction(SIGINT,&action,NULL) || sigaction(SIGTERM,&action,NULL) || sigaction(SIGUSR1,&action,NULL) || sigaction(SIGUSR2,&action,NULL)) {
        perror("sigaction");return 1;
    }
    const char *serial_mode=getenv("SFT_RENDER_SERIAL");
    serialize_renderer=serial_mode && !strcmp(serial_mode,"1");
    fprintf(stderr,"diagnostic run: argc=%d seconds=%.1f continuous=%d\n",argc,seconds,continuous);
    status_led_start();hdmi_audio_enable(1);
    session s={.lock=PTHREAD_MUTEX_INITIALIZER,.changed=PTHREAD_COND_INITIALIZER,
               .audio_lock=PTHREAD_MUTEX_INITIALIZER,.audio_changed=PTHREAD_COND_INITIALIZER,.status_reason=10};
    const char *parallel_mode=getenv("SFT_PARALLEL");
    s.parallel=parallel_mode && !strcmp(parallel_mode,"1");
    fprintf(stderr,"video pipeline: %s\n",s.parallel?"parallel (latest decoded frame)":"synchronous");
    const char *timing_path=getenv("SFT_AUDIO_TIMING");
    s.timing_enabled=timing_path!=NULL;
    pthread_t worker,audio_worker; int audio_started=0;
    if(pthread_create(&worker,NULL,video_thread,&s))return 1;
    pthread_mutex_lock(&s.lock);while(!s.initialized)pthread_cond_wait(&s.changed,&s.lock);pthread_mutex_unlock(&s.lock);
    libusb_context *usb=NULL;libusb_device_handle *dev=NULL;int claimed=0,rc=0;
    sft_parser *parser=&s.parser;
    if(atomic_load(&s.failed)){rc=1;goto done;}
    if(pthread_create(&audio_worker,NULL,audio_thread,&s)){rc=1;goto done;}
    audio_started=1;
    if(libusb_init(&usb)){rc=1;goto done;}
    dev=libusb_open_device_with_vid_pid(usb,0x1209,0x5f1e);
    if(!dev){fprintf(stderr,"Frame Tap not connected\n");rc=1;goto done;}
    if(libusb_claim_interface(dev,0)){fprintf(stderr,"cannot claim Frame Tap interface\n");rc=1;goto done;}claimed=1;
    double start=now(),next_key=start,last_packet=start,next_metadata=start;
    unsigned tries=0,metadata_tries=0;
    uint8_t buf[262144];
    while(!interrupted && !atomic_load(&s.stop) && (continuous || now()-start<seconds)){
        dock_notify_progress(now());
        if(atomic_exchange(&s.renew_metadata,0)){metadata_tries=0;next_metadata=now();atomic_store(&s.metadata_known,0);}
        if(!atomic_load(&s.metadata_known) && metadata_tries<14 && now()>=next_metadata) {
            unsigned char source[]="SFTM";int sent=0;
            libusb_bulk_transfer(dev,1,source,4,&sent,20);
            metadata_tries++;next_metadata=now()+0.15;
        }
        if(atomic_exchange(&s.need_key,0)){tries=0;next_key=now();}
        if(s.discard_until_key && now()>=next_key)tries=0;
        if(tries<14 && now()>=next_key){unsigned char key[]="SFTKSFTM";int sent=0;int r=libusb_bulk_transfer(dev,1,key,8,&sent,20);tries++;next_key=now()+0.15;if(!r&&sent==8)tries=14;}
        int got=0,r=libusb_bulk_transfer(dev,0x81,buf,sizeof buf,&got,100);
        uint64_t usb_complete_ns=monotonic_ns();
        if(r && r!=LIBUSB_ERROR_TIMEOUT){fprintf(stderr,"USB: %s\n",libusb_error_name(r));rc=1;break;}
        if(got){last_packet=now();if(sft_parser_feed_timed(parser,buf,(size_t)got,usb_complete_ns,packet,&s)){rc=1;break;}}
        if(continuous && now()-last_packet>15){fprintf(stderr,"USB: no stream or status packets for 15 seconds, reconnecting\n");rc=1;break;}
    }
done:
    if(claimed){unsigned char bye[]="SFTQ";int sent=0;libusb_bulk_transfer(dev,1,bye,4,&sent,20);libusb_release_interface(dev,0);}
    if(dev)libusb_close(dev);
    if(usb)libusb_exit(usb);
    atomic_store(&s.stop,1);pthread_mutex_lock(&s.lock);pthread_cond_broadcast(&s.changed);pthread_mutex_unlock(&s.lock);pthread_mutex_lock(&s.audio_lock);pthread_cond_broadcast(&s.audio_changed);pthread_mutex_unlock(&s.audio_lock);
    pthread_join(worker,NULL);
    if(audio_started)pthread_join(audio_worker,NULL);
    fprintf(stderr,"diagnostic exit: signal=%d sender=%d rc=%d\n",(int)interrupted,(int)interrupt_sender,rc);
    fprintf(stderr,"shown=%u received_audio=%u failed=%d\n",s.frames,s.audio,atomic_load(&s.failed));
    fprintf(stderr,"audio_queue_overflows=%u max_audio_write_ms=%.3f max_decode_show_ms=%.3f\n",s.audio_overflows,s.max_audio_write_ms,s.max_video_ms);
    fprintf(stderr,"decoded=%u skipped_obsolete_present=%u reader_waits_for_video=0\n",s.decoded,s.skipped_present);
    fprintf(stderr,"video ingress: queue_overflows=%u dropped_until_IDR=%u replaced_by_IDR=%u capacity=%u\n",s.video_queue_overflows,s.video_dropped,s.video_replaced,QUEUE);
    fprintf(stderr,"audio_reanchors=%u stale_audio_bytes=%llu\n",s.audio_reanchors,(unsigned long long)s.stale_audio_bytes);
    if(timing_path) {
        FILE *t=fopen(timing_path,"wx");
        if(!t){perror(timing_path);rc=1;}
        else {
            fprintf(t,"sequence,bytes,arrival_monotonic_s,pending_bytes\n");
            for(unsigned k=0;k<s.timing_count;k++)
                if(fprintf(t,"%u,%u,%.9f,%u\n",s.timing[k].seq,s.timing[k].bytes,s.timing[k].at,s.timing[k].pending)<0)rc=1;
            if(fclose(t))rc=1;
            if(s.timing_count!=s.audio){fprintf(stderr,"audio timing truncated\n");rc=1;}
        }
    }
    for(unsigned i=0;i<QUEUE;i++)free(s.q[i].data);
    pthread_cond_destroy(&s.audio_changed);pthread_mutex_destroy(&s.audio_lock);
    sft_parser_destroy(parser);pthread_cond_destroy(&s.changed);pthread_mutex_destroy(&s.lock);
    return rc||atomic_load(&s.failed);
}
