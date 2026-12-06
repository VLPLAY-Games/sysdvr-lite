/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "sink_parallel.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

typedef struct {
    pthread_mutex_t lock;pthread_cond_t changed;
    pthread_t owner,caller;
    int entered,unblock,reset,closed,fail;
    atomic_int refs[4],shows,control_started,show_done;
} state;
static void held(void *ctx,int id){state *t=ctx;atomic_fetch_add(&t->refs[id],1);}
static void released(void *ctx,int id){state *t=ctx;assert(atomic_fetch_sub(&t->refs[id],1)>0);}
static void check_owner(state *t){assert(pthread_equal(t->owner,pthread_self()));assert(!pthread_equal(t->caller,pthread_self()));}
static void mock_show(sink *s,const frame *f){
    state *t=s->priv;check_owner(t);assert(atomic_load(&t->refs[f->buf_id])==1);
    atomic_fetch_add(&t->shows,1);
    pthread_mutex_lock(&t->lock);t->entered=1;pthread_cond_broadcast(&t->changed);
    while(!t->unblock)pthread_cond_wait(&t->changed,&t->lock);
    pthread_mutex_unlock(&t->lock);
    assert(atomic_load(&t->refs[f->buf_id])==1);
}
static int mock_ready(sink *s){state *t=s->priv;check_owner(t);return !t->fail;}
static void mock_reset(sink *s){state *t=s->priv;check_owner(t);for(int i=0;i<4;i++)assert(!atomic_load(&t->refs[i]));t->reset++;}
static void mock_resume(sink *s){state *t=s->priv;check_owner(t);}
static void mock_wait(sink *s,const char *d,const char *a,int reason){(void)d;(void)a;(void)reason;mock_reset(s);}
static void mock_close(sink *s){state *t=s->priv;mock_reset(s);t->closed++;}
static sink *factory(void *ctx){state *t=ctx;t->owner=pthread_self();sink *s=calloc(1,sizeof *s);assert(s);s->priv=t;s->show=mock_show;s->reset_video=mock_reset;s->video_ready=mock_ready;s->resume=mock_resume;s->waiting=mock_wait;s->close=mock_close;return s;}
typedef struct{sink *s;state *t;} command;
static void *show_thread(void *ctx){command *c=ctx;frame f={.buf_id=3,.owner=c->t,.retain=held,.release=released};c->s->show(c->s,&f);atomic_store(&c->t->show_done,1);return NULL;}
static void *reset_thread(void *ctx){command *c=ctx;atomic_store(&c->t->control_started,1);c->s->reset_video(c->s);return NULL;}
int main(void){
    alarm(10);
    state t={.lock=PTHREAD_MUTEX_INITIALIZER,.changed=PTHREAD_COND_INITIALIZER,.caller=pthread_self()};
    sink *s=sink_parallel_wrap(factory,&t);assert(s && s->video_ready(s));
    frame f={.owner=&t,.retain=held,.release=released};
    f.buf_id=0;s->show(s,&f);
    pthread_mutex_lock(&t.lock);while(!t.entered)pthread_cond_wait(&t.changed,&t.lock);pthread_mutex_unlock(&t.lock);
    f.buf_id=1;s->show(s,&f);assert(atomic_load(&t.refs[1])==1);
    f.buf_id=2;s->show(s,&f);assert(!atomic_load(&t.refs[1]));assert(atomic_load(&t.refs[2])==1);
    command c={s,&t};pthread_t resetter;assert(!pthread_create(&resetter,NULL,reset_thread,&c));
    /* Reset may start before or after the first show returns. In both cases,
     * its acknowledgement must retire all old leases before decoder teardown. */
    pthread_mutex_lock(&t.lock);t.unblock=1;pthread_cond_broadcast(&t.changed);pthread_mutex_unlock(&t.lock);
    pthread_join(resetter,NULL);assert(t.reset==1);
    for(int i=0;i<4;i++)assert(!atomic_load(&t.refs[i]));
    s->resume(s);f.buf_id=3;s->show(s,&f);s->waiting(s,"v4l2","test",2);
    for(int i=0;i<4;i++)assert(!atomic_load(&t.refs[i]));
    sink_parallel_set_serialized(s,1);
    pthread_mutex_lock(&t.lock);t.unblock=0;t.entered=0;pthread_mutex_unlock(&t.lock);
    pthread_t submitter;assert(!pthread_create(&submitter,NULL,show_thread,&c));
    pthread_mutex_lock(&t.lock);while(!t.entered)pthread_cond_wait(&t.changed,&t.lock);
    assert(!atomic_load(&t.show_done));assert(atomic_load(&t.refs[3])==1);
    t.unblock=1;pthread_cond_broadcast(&t.changed);pthread_mutex_unlock(&t.lock);
    pthread_join(submitter,NULL);assert(atomic_load(&t.show_done));assert(!atomic_load(&t.refs[3]));
    sink_parallel_set_serialized(s,0);
    s->close(s);free(s);assert(t.closed==1);
    t.fail=1;t.reset=0;s=sink_parallel_wrap(factory,&t);assert(!s && t.closed==2);
    pthread_cond_destroy(&t.changed);pthread_mutex_destroy(&t.lock);
    puts("presenter: leases, replacement, reset, shutdown, failed startup OK");return 0;
}
