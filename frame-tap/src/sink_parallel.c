/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sink_parallel.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CMD_NONE, CMD_RESET, CMD_WAIT, CMD_RESUME, CMD_STOP };
typedef struct {
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t changed;
    sink_factory factory;
    void *factory_ctx;
    sink *real;
    frame next;
    int have_frame, command, argument, initialized;
    unsigned dropped, shown;
    unsigned long submitted,next_sequence,completed;
    int serialized;
    atomic_int failed;
} parallel;
static void release_frame(frame *f) {
    if(f->release)f->release(f->owner,f->buf_id);
}
static void *render(void *ctx) {
    parallel *p=ctx;
    p->real=p->factory(p->factory_ctx);
    if(p->real && p->real->warmup)p->real->warmup(p->real);
    if(!p->real || !p->real->video_ready(p->real))atomic_store(&p->failed,1);
    pthread_mutex_lock(&p->lock);
    p->initialized=1;pthread_cond_broadcast(&p->changed);
    for(;;) {
        while(!p->command && !p->have_frame)pthread_cond_wait(&p->changed,&p->lock);
        if(p->command) {
            int cmd=p->command,arg=p->argument;
            if(p->have_frame){release_frame(&p->next);p->have_frame=0;p->dropped++;}
            pthread_mutex_unlock(&p->lock);
            if(p->real) {
                if(cmd==CMD_RESET)p->real->reset_video(p->real);
                else if(cmd==CMD_RESUME)p->real->resume(p->real);
                else if(cmd==CMD_WAIT)p->real->waiting(p->real,"v4l2","plughw:CARD=HDMI,DEV=0",arg);
                else if(cmd==CMD_STOP){p->real->close(p->real);free(p->real);p->real=NULL;}
            }
            pthread_mutex_lock(&p->lock);
            p->command=CMD_NONE;pthread_cond_broadcast(&p->changed);
            if(cmd==CMD_STOP)break;
            continue;
        }
        frame f=p->next;unsigned long sequence=p->next_sequence;p->have_frame=0;
        pthread_mutex_unlock(&p->lock);
        if(!atomic_load(&p->failed)) {
            p->real->show(p->real,&f);
            if(!p->real->video_ready(p->real))atomic_store(&p->failed,1);
            else p->shown++;
        }
        release_frame(&f);
        pthread_mutex_lock(&p->lock);
        p->completed=sequence;pthread_cond_broadcast(&p->changed);
    }
    pthread_mutex_unlock(&p->lock);
    return NULL;
}
static void control(sink *s,int cmd,int arg) {
    parallel *p=s->priv;
    pthread_mutex_lock(&p->lock);
    p->argument=arg;p->command=cmd;pthread_cond_broadcast(&p->changed);
    while(p->command)pthread_cond_wait(&p->changed,&p->lock);
    pthread_mutex_unlock(&p->lock);
}
static void show(sink *s,const frame *f) {
    parallel *p=s->priv;
    if(!f->retain || !f->release || atomic_load(&p->failed)){atomic_store(&p->failed,1);return;}
    f->retain(f->owner,f->buf_id);
    pthread_mutex_lock(&p->lock);
    if(p->have_frame){release_frame(&p->next);p->dropped++;}
    p->next=*f;p->have_frame=1;p->next_sequence=++p->submitted;
    unsigned long sequence=p->next_sequence;
    pthread_cond_broadcast(&p->changed);
    while(p->serialized && p->completed<sequence && !atomic_load(&p->failed))pthread_cond_wait(&p->changed,&p->lock);
    pthread_mutex_unlock(&p->lock);
}
void sink_parallel_set_serialized(sink *s,int serialized) {
    parallel *p=s->priv;
    pthread_mutex_lock(&p->lock);
    if(p->serialized!=serialized){p->serialized=serialized;fprintf(stderr,"render A/B: %s\n",serialized?"serialized":"parallel");}
    pthread_mutex_unlock(&p->lock);
}
static int ready(sink *s){parallel *p=s->priv;return !atomic_load(&p->failed);}
static void reset(sink *s){control(s,CMD_RESET,0);}
static void resume(sink *s){control(s,CMD_RESUME,0);}
static void waiting(sink *s,const char *dec,const char *audio,int reason){(void)dec;(void)audio;control(s,CMD_WAIT,reason);}
static void close_sink(sink *s) {
    parallel *p=s->priv;
    control(s,CMD_STOP,0);pthread_join(p->thread,NULL);
    fprintf(stderr,"parallel presenter: shown=%u superseded=%u failed=%d\n",p->shown,p->dropped,atomic_load(&p->failed));
    pthread_cond_destroy(&p->changed);pthread_mutex_destroy(&p->lock);free(p);
}
sink *sink_parallel_wrap(sink_factory factory,void *ctx) {
    sink *s=calloc(1,sizeof *s);parallel *p=calloc(1,sizeof *p);
    if(!s || !p){free(s);free(p);return NULL;}
    pthread_mutex_init(&p->lock,NULL);pthread_cond_init(&p->changed,NULL);
    atomic_init(&p->failed,0);p->factory=factory;p->factory_ctx=ctx;
    s->priv=p;s->show=show;s->reset_video=reset;s->resume=resume;s->waiting=waiting;s->video_ready=ready;s->close=close_sink;
    if(pthread_create(&p->thread,NULL,render,p)){
        pthread_cond_destroy(&p->changed);pthread_mutex_destroy(&p->lock);free(p);free(s);return NULL;
    }
    pthread_mutex_lock(&p->lock);
    while(!p->initialized)pthread_cond_wait(&p->changed,&p->lock);
    pthread_mutex_unlock(&p->lock);
    if(atomic_load(&p->failed)){close_sink(s);free(s);return NULL;}
    return s;
}
#ifndef SFT_PRESENTER_TEST
struct drm_options{const char *dev;int w,h,scale;};
static sink *create_drm(void *ctx){struct drm_options *o=ctx;return sink_drm_new(o->dev,o->w,o->h,o->scale);}
sink *sink_parallel_drm_new(const char *dev,int w,int h,int scale){
    struct drm_options o={dev,w,h,scale};return sink_parallel_wrap(create_drm,&o);
}
#endif
