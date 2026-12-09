/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "sink_nv12.h"
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

enum { CACHE_SIZE=24 };
typedef struct {
    uint32_t fb;
    int fd; /* duplicate pins allocation identity, not a decoder reuse lease */
    dev_t dev; ino_t ino;
    void *owner; int buf_id,w,h,stride[2];
} cached_fb;

enum { FB, CRTC, SX, SY, SW, SH, DX, DY, DW, DH, ENCODING, RANGE, ZPOS, PROPS };
static const char *names[PROPS]={"FB_ID","CRTC_ID","SRC_X","SRC_Y","SRC_W","SRC_H",
    "CRTC_X","CRTC_Y","CRTC_W","CRTC_H","COLOR_ENCODING","COLOR_RANGE","zpos"};
struct nv12_scanout {
    int fd,w,h;
    uint32_t crtc,plane,prop[PROPS],fb;
    uint64_t encoding,range,zpos,original_zpos,submit_ns;
    frame held;
    int have_held;
    cached_fb cache[CACHE_SIZE];
};
static void drop_cached(nv12_scanout *p,cached_fb *c) {
    if(!c->fb)return;
    drmModeRmFB(p->fd,c->fb);close(c->fd);memset(c,0,sizeof *c);
}
static cached_fb *import_cached(nv12_scanout *p,const frame *f) {
    struct stat st;
    if(fstat(f->dmabuf_fd,&st))return NULL;
    cached_fb *slot=NULL;
    for(int i=0;i<CACHE_SIZE;i++) {
        cached_fb *c=&p->cache[i];
        if(c->fb && c->dev==st.st_dev && c->ino==st.st_ino &&
           c->owner==f->owner && c->buf_id==f->buf_id && c->w==f->width &&
           c->h==f->height && c->stride[0]==f->stride[0] && c->stride[1]==f->stride[1])return c;
        if(!c->fb)slot=c;
    }
    /* Bounded fallback for other decoder pools: never evict current scanout. */
    if(!slot)for(int i=0;i<CACHE_SIZE;i++)if(p->cache[i].fb!=p->fb){slot=&p->cache[i];break;}
    if(!slot)return NULL;
    int pin=fcntl(f->dmabuf_fd,F_DUPFD_CLOEXEC,0);
    if(pin<0)return NULL;
    uint32_t handle=0,fb=0;
    if(drmPrimeFDToHandle(p->fd,pin,&handle)){close(pin);return NULL;}
    uint32_t handles[4]={handle,handle},pitches[4]={f->stride[0],f->stride[1]},
        offsets[4]={0,(uint32_t)(f->stride[0]*f->height)};
    int rc=drmModeAddFB2(p->fd,f->width,f->height,DRM_FORMAT_NV12,handles,pitches,offsets,&fb,0);
    struct drm_gem_close gc={.handle=handle};drmIoctl(p->fd,DRM_IOCTL_GEM_CLOSE,&gc);
    if(rc){close(pin);return NULL;}
    drop_cached(p,slot);
    *slot=(cached_fb){.fb=fb,.fd=pin,.dev=st.st_dev,.ino=st.st_ino,
        .owner=f->owner,.buf_id=f->buf_id,.w=f->width,.h=f->height,
        .stride={f->stride[0],f->stride[1]}};
    return slot;
}
static int commit(nv12_scanout *p,const uint64_t *values,uint32_t flags) {
    drmModeAtomicReq *r=drmModeAtomicAlloc();if(!r)return -1;
    int rc=0;
    for(int i=0;i<PROPS;i++)if(p->prop[i] && drmModeAtomicAddProperty(r,p->plane,p->prop[i],values[i])<0){rc=-1;break;}
    if(!rc)rc=drmModeAtomicCommit(p->fd,r,flags,NULL);
    drmModeAtomicFree(r);return rc;
}
static int inspect(nv12_scanout *p,drmModePlane *plane) {
    int overlay=0,enc=0,range=0,zpos=0;
    drmModeObjectProperties *ps=drmModeObjectGetProperties(p->fd,plane->plane_id,DRM_MODE_OBJECT_PLANE);
    if(!ps)return 0;
    memset(p->prop,0,sizeof p->prop);
    for(unsigned j=0;j<ps->count_props;j++) {
        drmModePropertyRes *prop=drmModeGetProperty(p->fd,ps->props[j]);if(!prop)continue;
        if(!strcmp(prop->name,"type") && ps->prop_values[j]==DRM_PLANE_TYPE_OVERLAY)overlay=1;
        for(int k=0;k<PROPS;k++)if(!strcmp(prop->name,names[k]))p->prop[k]=prop->prop_id;
        if(!strcmp(prop->name,"COLOR_ENCODING"))for(int k=0;k<prop->count_enums;k++)
            if(!strcmp(prop->enums[k].name,"ITU-R BT.709 YCbCr")){p->encoding=prop->enums[k].value;enc=1;}
        if(!strcmp(prop->name,"COLOR_RANGE"))for(int k=0;k<prop->count_enums;k++)
            if(!strcmp(prop->enums[k].name,"YCbCr limited range")){p->range=prop->enums[k].value;range=1;}
        if(!strcmp(prop->name,"zpos") && !(prop->flags&DRM_MODE_PROP_IMMUTABLE) && prop->count_values==2) {
            p->zpos=prop->values[1];p->original_zpos=ps->prop_values[j];zpos=1;
        }
        drmModeFreeProperty(prop);
    }
    drmModeFreeObjectProperties(ps);
    for(int k=0;k<PROPS;k++)if(!p->prop[k])return 0;
    return overlay && enc && range && zpos;
}
nv12_scanout *nv12_scanout_new(int fd,unsigned crtc,int w,int h) {
    if(drmSetClientCap(fd,DRM_CLIENT_CAP_ATOMIC,1))return NULL;
    drmModeRes *r=drmModeGetResources(fd);int ci=-1;
    for(int i=0;r && i<r->count_crtcs;i++)if(r->crtcs[i]==crtc)ci=i;
    drmModeFreeResources(r);if(ci<0 || ci>=32)return NULL;
    nv12_scanout *p=calloc(1,sizeof *p);if(!p)return NULL;
    p->fd=fd;p->crtc=crtc;p->w=w;p->h=h;
    drmModePlaneRes *pr=drmModeGetPlaneResources(fd);
    for(unsigned i=0;pr && i<pr->count_planes;i++) {
        drmModePlane *plane=drmModeGetPlane(fd,pr->planes[i]);
        if(!plane)continue;
        int supports=0;
        for(unsigned j=0;j<plane->count_formats;j++)if(plane->formats[j]==DRM_FORMAT_NV12)supports=1;
        if(supports && !plane->crtc_id && (plane->possible_crtcs&(1u<<ci)) && inspect(p,plane))p->plane=plane->plane_id;
        drmModeFreePlane(plane);if(p->plane)break;
    }
    drmModeFreePlaneResources(pr);
    if(!p->plane){fprintf(stderr,"drm: direct NV12 unavailable: no free compatible BT.709 plane; using GPU\n");free(p);return NULL;}
    fprintf(stderr,"drm: direct NV12 candidate plane=%u (first frame requires atomic TEST_ONLY)\n",p->plane);
    return p;
}
static int show_or_test(nv12_scanout *p,const frame *f,uint64_t *vblank_ns,int test_only) {
    if(!p || f->fmt!=PIX_NV12 || f->dmabuf_fd<0 || !f->retain || !f->release)return -1;
    cached_fb *cached=import_cached(p,f);if(!cached)return -1;
    uint32_t fb=cached->fb;
    int w=f->visible_width?f->visible_width:f->width,h=f->visible_height?f->visible_height:f->height;
    int dw=p->w,dh=(int)((long)h*dw/w);
    if(dh>p->h){dh=p->h;dw=(int)((long)w*dh/h);}
    uint64_t values[PROPS]={fb,p->crtc,0,0,(uint64_t)w<<16,(uint64_t)h<<16,
        (p->w-dw)/2,(p->h-dh)/2,dw,dh,p->encoding,p->range,p->zpos};
    if((test_only || !p->fb) && commit(p,values,DRM_MODE_ATOMIC_TEST_ONLY))return -1;
    if(test_only)return 0;
    f->retain(f->owner,f->buf_id);
    /* Blocking atomic commit completes the switch before releasing the old
     * decoder lease. No raw decoder buffer is returned while still scanned. */
    struct timespec submitted;
    clock_gettime(CLOCK_MONOTONIC,&submitted);
    p->submit_ns=(uint64_t)submitted.tv_sec*1000000000ull+submitted.tv_nsec;
    if(commit(p,values,0)){f->release(f->owner,f->buf_id);return -1;}
    if(p->have_held)p->held.release(p->held.owner,p->held.buf_id);
    p->held=*f;p->have_held=1;p->fb=fb;
    uint64_t sequence=0,tick=0;
    if(vblank_ns)*vblank_ns=!drmCrtcGetSequence(p->fd,p->crtc,&sequence,&tick)?tick:0;
    return 0;
}
uint64_t nv12_scanout_submit_ns(const nv12_scanout *p) {
    return p?p->submit_ns:0;
}
int nv12_scanout_test(nv12_scanout *p,const frame *f) {
    return show_or_test(p,f,NULL,1);
}
int nv12_scanout_show(nv12_scanout *p,const frame *f,uint64_t *vblank_ns) {
    return show_or_test(p,f,vblank_ns,0);
}
int nv12_scanout_clear(nv12_scanout *p) {
    if(!p)return 0;
    uint64_t values[PROPS]={0};values[ENCODING]=p->encoding;values[RANGE]=p->range;values[ZPOS]=p->original_zpos;
    if(p->fb && commit(p,values,0))return -1;
    p->fb=0;
    if(p->have_held){p->held.release(p->held.owner,p->held.buf_id);p->have_held=0;}
    for(int i=0;i<CACHE_SIZE;i++)drop_cached(p,&p->cache[i]);
    return 0;
}
void nv12_scanout_free(nv12_scanout *p) {
    if(!p)return;
    if(nv12_scanout_clear(p)) {
        /* Never release a still-scanned decoder allocation. The worker must
         * terminate instead of letting decoder teardown reuse its storage. */
        fprintf(stderr,"drm: cannot retire NV12 scanout; terminating worker\n");
        _Exit(1);
    }
    free(p);
}
