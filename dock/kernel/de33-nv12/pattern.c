/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Isolated hardware diagnostic. Default is atomic TEST_ONLY, no modeset. */
#define _POSIX_C_SOURCE 200809L
#include "sink_nv12.h"
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <linux/dma-heap.h>
#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
static volatile sig_atomic_t stopped;
static void stop(int sig){(void)sig;stopped=1;}
static void retain(void *p,int id){(void)id;(*(int*)p)++;}
static void release(void *p,int id){(void)id;(*(int*)p)--;}
static int clip(double v){int i=(int)(v+0.5);return i<0?0:i>255?255:i;}
static void rgb(int x,int y,int w,int h,int *r,int *g,int *b){
    static const int bars[8][3]={{255,255,255},{255,255,0},{0,255,255},{0,255,0},
        {255,0,255},{255,0,0},{0,0,255},{0,0,0}};
    if(y>=h-2){*r=*g=*b=255;return;}
    if(y>=h*3/4){*r=*g=*b=x*255/(w-1);return;}
    int i=x*8/w;*r=bars[i][0];*g=bars[i][1];*b=bars[i][2];
}
int main(int argc,char **argv){
    int w=1920,h=1080,show=0,seconds=15,gray=0,tight=0;
    const char *duration=getenv("NV12_PATTERN_SECONDS");
    if(duration){
        char *end;long value=strtol(duration,&end,10);
        if(!*duration || *end || value<1 || value>60)return 2;
        seconds=(int)value;
    }
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--720")){w=1280;h=720;}
        else if(!strcmp(argv[i],"--show"))show=1;
        else if(!strcmp(argv[i],"--gray"))gray=1;
        else if(!strcmp(argv[i],"--tight"))tight=1;
        else {fprintf(stderr,"usage: %s [--720] [--gray] [--tight] [--show]\n",argv[0]);return 2;}
    }
    int result=1,fd=-1,heap=-1,memfd=-1,leases=0;
    nv12_scanout *sink=NULL;void *mem=MAP_FAILED;
    int storage=tight?h:((h+15)&~15);size_t len=(size_t)w*storage*3/2;
    fd=open("/dev/dri/card0",O_RDWR|O_CLOEXEC);
    if(fd<0 || drmSetMaster(fd)){perror("DRM master (stop dock workers first)");goto done;}
    drmModeRes *res=drmModeGetResources(fd);unsigned crtc=0;int dw=0,dh=0;
    if(!res)goto done;
    for(int i=0;i<res->count_crtcs;i++){
        drmModeCrtc *c=drmModeGetCrtc(fd,res->crtcs[i]);
        if(c && c->mode_valid){crtc=c->crtc_id;dw=c->mode.hdisplay;dh=c->mode.vdisplay;}
        drmModeFreeCrtc(c);if(crtc)break;
    }
    drmModeFreeResources(res);
    if(!crtc){fprintf(stderr,"No existing active CRTC; refusing modeset\n");goto done;}
    sink=nv12_scanout_new(fd,crtc,dw,dh);if(!sink)goto done;
    heap=open("/dev/dma_heap/default_cma_region",O_RDONLY|O_CLOEXEC);
    if(heap<0){perror("CMA heap");goto done;}
    struct dma_heap_allocation_data alloc={.len=len,.fd_flags=O_RDWR|O_CLOEXEC};
    if(ioctl(heap,DMA_HEAP_IOCTL_ALLOC,&alloc)){perror("DMA alloc");goto done;}
    memfd=alloc.fd;mem=mmap(NULL,len,PROT_READ|PROT_WRITE,MAP_SHARED,memfd,0);
    if(mem==MAP_FAILED){perror("mmap");goto done;}
    struct dma_buf_sync sync={.flags=DMA_BUF_SYNC_START|DMA_BUF_SYNC_WRITE};
    if(ioctl(memfd,DMA_BUF_IOCTL_SYNC,&sync)){perror("CPU sync start");goto done;}
    unsigned char *Y=mem,*UV=Y+w*storage;
    /* Poison allocation padding green; it must never reach visible scanout. */
    memset(Y,145,w*storage);memset(UV,54,w*storage/2);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        int r,g,b;rgb(x,y,w,h,&r,&g,&b);
        if(gray)r=g=b=x*255/(w-1);
        double l=.2126*r+.7152*g+.0722*b;
        Y[y*w+x]=clip(16+219*l/255);
        if(!(x&1) && !(y&1)){
            UV[(y/2)*w+x]=clip(128+224*(b-l)/(1.8556*255));
            UV[(y/2)*w+x+1]=clip(128+224*(r-l)/(1.5748*255));
        }
    }
    sync.flags=DMA_BUF_SYNC_END|DMA_BUF_SYNC_WRITE;
    if(ioctl(memfd,DMA_BUF_IOCTL_SYNC,&sync)){perror("CPU sync end");goto done;}
    frame f={.width=w,.height=storage,.visible_width=w,.visible_height=h,
        .fmt=PIX_NV12,.stride={w,w},.dmabuf_fd=memfd,.owner=&leases,
        .retain=retain,.release=release};
    if(nv12_scanout_test(sink,&f)){perror("NV12 atomic TEST_ONLY");goto done;}
    fprintf(stderr,"NV12 TEST_ONLY passed: %dx%d storage=%d -> %dx%d\n",w,h,storage,dw,dh);
    if(show){
        struct sigaction action={.sa_handler=stop};sigemptyset(&action.sa_mask);
        sigaction(SIGTERM,&action,NULL);sigaction(SIGINT,&action,NULL);
        if(nv12_scanout_show(sink,&f,NULL)){perror("NV12 show");goto done;}
        struct timespec delay={.tv_sec=1};
        for(int i=0;i<seconds && !stopped;i++)nanosleep(&delay,NULL);
    }
    result=0;
done:
    nv12_scanout_free(sink);
    if(leases){fprintf(stderr,"Unexpected outstanding leases: %d\n",leases);result=1;}
    if(mem!=MAP_FAILED)munmap(mem,len);
    if(memfd>=0)close(memfd);
    if(heap>=0)close(heap);
    if(fd>=0)close(fd);
    return result;
}
