/* SPDX-License-Identifier: GPL-2.0-or-later
 * Experimental Raspberry Pi stateful H.264 V4L2 M2M backend.
 * Compile separately against each client's frame ABI; never link the two ABIs.
 * A whole Annex-B access unit is queued, firmware manages reference pictures.
 */
#define _GNU_SOURCE
#ifdef RPI_LEGACY
#include "../../src/decoder.h"
#else
#include "../../frame-tap/src/decoder.h"
#endif
#include "../../frame-tap/src/h264_parse.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define OUTPUTS 4
#define CAPTURES 24
#define MAX_AU (2u * 1024u * 1024u)
typedef struct { void *ptr; size_t size; int busy, dmafd; } buffer;
typedef struct {
    int fd, configured, out_stream, cap_stream, width, height, stride;
    unsigned out_count, cap_count;
    buffer out[OUTPUTS], cap[CAPTURES];
    h264_sps sps;
    int have_sps, has_picture, invalid;
} bcm;

static int call(int fd, unsigned long request, void *arg) {
    int result;
    do result=ioctl(fd,request,arg); while(result<0 && errno==EINTR);
    return result;
}
static double monotonic(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec+t.tv_nsec/1e9;
}
static int queue_capture(bcm *b,unsigned index) {
    struct v4l2_plane plane={.length=(unsigned)b->cap[index].size};
    struct v4l2_buffer v={.type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
        .memory=V4L2_MEMORY_MMAP,.index=index,.length=1,.m.planes=&plane};
    return call(b->fd,VIDIOC_QBUF,&v);
}
static int allocate(bcm *b,unsigned type,buffer *buffers,unsigned wanted,unsigned limit,unsigned *count) {
    struct v4l2_requestbuffers req={.type=type,.memory=V4L2_MEMORY_MMAP,.count=wanted};
    if(call(b->fd,VIDIOC_REQBUFS,&req)<0 || req.count<wanted || req.count>limit)return -1;
    *count=req.count;
    for(unsigned i=0;i<*count;i++) {
        struct v4l2_plane planes[VIDEO_MAX_PLANES]={0};
        struct v4l2_buffer v={.type=type,.memory=V4L2_MEMORY_MMAP,.index=i,
            .length=VIDEO_MAX_PLANES,.m.planes=planes};
        if(call(b->fd,VIDIOC_QUERYBUF,&v)<0 || v.length!=1)return -1;
        buffers[i].size=planes[0].length;
        buffers[i].ptr=mmap(NULL,planes[0].length,PROT_READ|PROT_WRITE,MAP_SHARED,b->fd,planes[0].m.mem_offset);
        if(buffers[i].ptr==MAP_FAILED)return -1;
        if(type==V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE) {
            struct v4l2_exportbuffer exp={.type=type,.index=i,.flags=O_CLOEXEC|O_RDONLY};
            buffers[i].dmafd=call(b->fd,VIDIOC_EXPBUF,&exp)<0 ? -1 : exp.fd;
            if(queue_capture(b,i)<0)return -1;
        }
    }
    return 0;
}
static int configure(bcm *b) {
    struct v4l2_format f={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE};
    f.fmt.pix_mp.width=b->sps.width; f.fmt.pix_mp.height=b->sps.height;
    f.fmt.pix_mp.pixelformat=V4L2_PIX_FMT_H264;
    f.fmt.pix_mp.num_planes=1;f.fmt.pix_mp.plane_fmt[0].sizeimage=MAX_AU;
    if(call(b->fd,VIDIOC_S_FMT,&f)<0 || f.fmt.pix_mp.pixelformat!=V4L2_PIX_FMT_H264)return -1;
    memset(&f,0,sizeof f);f.type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    f.fmt.pix_mp.width=b->sps.width;f.fmt.pix_mp.height=b->sps.height;
    f.fmt.pix_mp.pixelformat=V4L2_PIX_FMT_NV12;f.fmt.pix_mp.num_planes=1;
    if(call(b->fd,VIDIOC_S_FMT,&f)<0 || f.fmt.pix_mp.pixelformat!=V4L2_PIX_FMT_NV12 || f.fmt.pix_mp.num_planes!=1)return -1;
    b->width=(int)f.fmt.pix_mp.width;b->height=(int)f.fmt.pix_mp.height;
    b->stride=(int)f.fmt.pix_mp.plane_fmt[0].bytesperline;
    if(b->width<b->sps.width || b->height<b->sps.height || b->width>1920 || b->height>1088 || b->stride<b->width)return -1;
    struct v4l2_control minimum={.id=V4L2_CID_MIN_BUFFERS_FOR_CAPTURE};
    unsigned captures=8;
    if(!call(b->fd,VIDIOC_G_CTRL,&minimum) && minimum.value>6)captures=(unsigned)minimum.value+2;
    if(captures>CAPTURES)return -1;
    if(allocate(b,V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,b->out,OUTPUTS,OUTPUTS,&b->out_count)<0 ||
       allocate(b,V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,b->cap,captures,CAPTURES,&b->cap_count)<0)return -1;
    for(unsigned i=0;i<b->cap_count;i++)
        if(b->cap[i].size<(size_t)b->stride*b->height*3/2)return -1;
    int type=V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    if(call(b->fd,VIDIOC_STREAMON,&type)<0)return -1;
    b->out_stream=1;type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if(call(b->fd,VIDIOC_STREAMON,&type)<0)return -1;
    b->cap_stream=1;b->configured=1;
    fprintf(stderr,"bcm2835: hardware H264 %dx%d NV12 stride=%d capture=%u dmabuf=%s\n",
        b->width,b->height,b->stride,b->cap_count,b->cap[0].dmafd>=0?"yes":"no (CPU conversion fallback)");
    return 0;
}
/* Firmware may discover aligned geometry/reference requirements only after
 * the first SPS. Rebuild CAPTURE without discarding queued compressed input. */
static int capture_changed(bcm *b) {
    struct v4l2_format f={.type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE};
    if(call(b->fd,VIDIOC_G_FMT,&f)<0)return -1;
    unsigned w=f.fmt.pix_mp.width,h=f.fmt.pix_mp.height;
    unsigned stride=f.fmt.pix_mp.plane_fmt[0].bytesperline;
    if(f.fmt.pix_mp.pixelformat!=V4L2_PIX_FMT_NV12 || f.fmt.pix_mp.num_planes!=1 ||
       w<(unsigned)b->sps.width || h<(unsigned)b->sps.height || w>1920 || h>1088 || stride<w)return -1;
    int type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if(b->cap_stream && call(b->fd,VIDIOC_STREAMOFF,&type)<0)return -1;
    b->cap_stream=0;
    for(unsigned i=0;i<b->cap_count;i++) {
        if(b->cap[i].dmafd>=0)close(b->cap[i].dmafd);
        if(b->cap[i].ptr && b->cap[i].ptr!=MAP_FAILED)munmap(b->cap[i].ptr,b->cap[i].size);
        b->cap[i]=(buffer){.dmafd=-1};
    }
    b->cap_count=0;
    struct v4l2_requestbuffers release={.type=type,.memory=V4L2_MEMORY_MMAP,.count=0};
    if(call(b->fd,VIDIOC_REQBUFS,&release)<0)return -1;
    b->width=(int)w;b->height=(int)h;b->stride=(int)stride;
    struct v4l2_control minimum={.id=V4L2_CID_MIN_BUFFERS_FOR_CAPTURE};
    unsigned count=8;
    if(!call(b->fd,VIDIOC_G_CTRL,&minimum) && minimum.value>6)count=(unsigned)minimum.value+2;
    if(count>CAPTURES || allocate(b,type,b->cap,count,CAPTURES,&b->cap_count)<0)return -1;
    for(unsigned i=0;i<b->cap_count;i++)
        if(b->cap[i].size<(size_t)b->stride*b->height*3/2)return -1;
    if(call(b->fd,VIDIOC_STREAMON,&type)<0)return -1;
    b->cap_stream=1;
    fprintf(stderr,"bcm2835: capture renegotiated %dx%d stride=%d buffers=%u\n",b->width,b->height,b->stride,b->cap_count);
    return 0;
}
static int events(bcm *b) {
    for(;;) {
        struct v4l2_event event={0};
        if(call(b->fd,VIDIOC_DQEVENT,&event)<0) {
            /* Empty nonblocking event queue uses ENOENT, unlike DQBUF. */
            if(errno==ENOENT || errno==EAGAIN)return 0;
            perror("bcm2835 DQEVENT");return -1;
        }
        if(event.type==V4L2_EVENT_SOURCE_CHANGE && capture_changed(b)<0)return -1;
    }
}
static void inspect(void *ctx,const uint8_t *nal,size_t size) {
    bcm *b=ctx;if(!size)return;
    unsigned type=nal[0]&31;
    if(type==7) {
        h264_sps sps;
        if(h264_parse_sps(nal,size,&sps)<0 || sps.width<32 || sps.width>1920 || sps.height<32 || sps.height>1088) {b->invalid=1;return;}
        if(b->configured && (sps.width!=b->sps.width || sps.height!=b->sps.height)) {b->invalid=1;return;}
        b->sps=sps;b->have_sps=1;
    }
    if(type==1 || type==5)b->has_picture=1;
}
/* All callbacks run on the caller's decode thread. A returned CAPTURE buffer
 * is requeued only after the sink finishes sampling it (its GL path glFinish).
 */
static int drain(decoder *d,int *shown) {
    bcm *b=d->priv;
    if(events(b)<0)return -1;
    for(;;) {
        struct v4l2_plane planes[VIDEO_MAX_PLANES]={0};
        struct v4l2_buffer v={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
            .memory=V4L2_MEMORY_MMAP,.length=VIDEO_MAX_PLANES,.m.planes=planes};
        if(call(b->fd,VIDIOC_DQBUF,&v)<0) {if(errno==EAGAIN)break;perror("bcm2835 output DQBUF");return -1;}
        if(v.index>=b->out_count || (v.flags&V4L2_BUF_FLAG_ERROR)){fprintf(stderr,"bcm2835 output index=%u flags=%#x\n",v.index,v.flags);return -1;}
        b->out[v.index].busy=0;
    }
    for(;;) {
        struct v4l2_plane planes[VIDEO_MAX_PLANES]={0};
        struct v4l2_buffer v={.type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
            .memory=V4L2_MEMORY_MMAP,.length=VIDEO_MAX_PLANES,.m.planes=planes};
        if(call(b->fd,VIDIOC_DQBUF,&v)<0) {if(errno==EAGAIN || errno==EPIPE)break;perror("bcm2835 capture DQBUF");return -1;}
        if(v.index>=b->cap_count || v.length!=1 || planes[0].data_offset ||
           planes[0].bytesused>b->cap[v.index].size || (v.flags&V4L2_BUF_FLAG_ERROR)){fprintf(stderr,"bcm2835 capture index=%u planes=%u offset=%u used=%u flags=%#x\n",v.index,v.length,planes[0].data_offset,planes[0].bytesused,v.flags);return -1;}
        if(planes[0].bytesused) {
            frame f={.width=b->width,.height=b->height,.fmt=PIX_NV12,.stride={b->stride,b->stride,0},
                .dmabuf_fd=b->cap[v.index].dmafd,.buf_id=(int)v.index,.uncached=1,
                .ts=(uint64_t)v.timestamp.tv_sec*1000000+(uint64_t)v.timestamp.tv_usec};
            f.data[0]=b->cap[v.index].ptr;f.data[1]=f.data[0]+(size_t)b->stride*b->height;
#ifndef RPI_LEGACY
            f.visible_width=b->sps.width;f.visible_height=b->sps.height;
            f.recv_ns=f.ts*1000;
#endif
            if(d->cb)d->cb(d->cb_ctx,&f);
            ++*shown;
        }
        if(queue_capture(b,v.index)<0)return -1;
    }
    return 0;
}
static int decode(decoder *d,const uint8_t *data,size_t size,uint64_t ts) {
    bcm *b=d->priv;b->has_picture=0;
    if(!size || size>MAX_AU || b->invalid){fprintf(stderr,"bcm2835 invalid AU size=%zu invalid=%d\n",size,b->invalid);return -1;}
    h264_split_annexb(data,size,inspect,b);
    if(b->invalid || !b->have_sps){fprintf(stderr,"bcm2835 invalid SPS invalid=%d have=%d size=%zu\n",b->invalid,b->have_sps,size);return -1;}
    if(!b->configured && configure(b)<0) {perror("bcm2835 configure");return -1;}
    int shown=0,index=-1;
    double deadline=monotonic()+1.0;
    while(index<0) {
        /* Feed firmware before rendering a previous decoded picture: the
         * synchronous sink can take most of a frame interval on VC4. */
        for(unsigned i=0;i<b->out_count;i++)if(!b->out[i].busy){index=(int)i;break;}
        if(index>=0)break;
        if(drain(d,&shown)<0)return -1;
        for(unsigned i=0;i<b->out_count;i++)if(!b->out[i].busy){index=(int)i;break;}
        if(index>=0)break;
        if(monotonic()>=deadline)return -1;
        struct pollfd p={.fd=b->fd,.events=POLLIN|POLLOUT|POLLPRI};
        if(poll(&p,1,10)<0 && errno!=EINTR)return -1;
    }
    if(size>b->out[index].size)return -1;
    memcpy(b->out[index].ptr,data,size);
    struct v4l2_plane plane={.length=(unsigned)b->out[index].size,.bytesused=(unsigned)size};
    struct v4l2_buffer v={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,.memory=V4L2_MEMORY_MMAP,
        .index=(unsigned)index,.length=1,.m.planes=&plane,
        .timestamp={.tv_sec=(long)(ts/1000000),.tv_usec=(long)(ts%1000000)}};
    if(call(b->fd,VIDIOC_QBUF,&v)<0)return -1;
    b->out[index].busy=1;
    /* No wait for standalone SPS/PPS. Firmware can need multiple AUs at
     * startup; bounded waits allow the next AU through rather than deadlock.
     * Once running, poll returns immediately as soon as a picture is ready.
     */
    deadline=monotonic()+0.020;
    do {
        if(drain(d,&shown)<0)return -1;
        if(shown || !b->has_picture)break;
        struct pollfd p={.fd=b->fd,.events=POLLIN|POLLPRI};
        if(poll(&p,1,2)<0 && errno!=EINTR)return -1;
    }while(monotonic()<deadline);
    return 0;
}
static void close_decoder(decoder *d) {
    bcm *b=d->priv;
    if(b->fd>=0) {
        int type=V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        if(b->out_stream)call(b->fd,VIDIOC_STREAMOFF,&type);
        type=V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        if(b->cap_stream)call(b->fd,VIDIOC_STREAMOFF,&type);
        close(b->fd);
    }
    for(unsigned i=0;i<OUTPUTS;i++)if(b->out[i].ptr && b->out[i].ptr!=MAP_FAILED)munmap(b->out[i].ptr,b->out[i].size);
    for(unsigned i=0;i<CAPTURES;i++) {
        if(b->cap[i].dmafd>=0)close(b->cap[i].dmafd);
        if(b->cap[i].ptr && b->cap[i].ptr!=MAP_FAILED)munmap(b->cap[i].ptr,b->cap[i].size);
    }
    free(b);
}
static int try_device(const char *path) {
    int fd=open(path,O_RDWR|O_NONBLOCK|O_CLOEXEC);if(fd<0)return -1;
    struct v4l2_capability cap={0};
    if(!call(fd,VIDIOC_QUERYCAP,&cap) && !strcmp((char *)cap.driver,"bcm2835-codec")) {
        unsigned caps=cap.capabilities&V4L2_CAP_DEVICE_CAPS?cap.device_caps:cap.capabilities;
        if((caps&V4L2_CAP_VIDEO_M2M_MPLANE) && (caps&V4L2_CAP_STREAMING)) {
            for(unsigned i=0;;i++) {
                struct v4l2_fmtdesc fmt={.type=V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,.index=i};
                if(call(fd,VIDIOC_ENUM_FMT,&fmt)<0)break;
                if(fmt.pixelformat==V4L2_PIX_FMT_H264)return fd;
            }
        }
    }
    close(fd);return -1;
}
decoder *decoder_v4l2_new(const decoder_opts *opts) {
    decoder *d=calloc(1,sizeof *d);bcm *b=calloc(1,sizeof *b);
    if(!d || !b){free(d);free(b);return NULL;}
    b->fd=-1;for(unsigned i=0;i<CAPTURES;i++)b->cap[i].dmafd=-1;
    if(opts && opts->device)b->fd=try_device(opts->device);
    else for(unsigned i=0;i<64 && b->fd<0;i++) {
        char path[32];snprintf(path,sizeof path,"/dev/video%u",i);b->fd=try_device(path);
    }
    if(b->fd<0){fprintf(stderr,"bcm2835: no stateful H264 decoder (load bcm2835-codec; normally /dev/video10)\n");free(b);free(d);return NULL;}
    struct v4l2_event_subscription sub={.type=V4L2_EVENT_SOURCE_CHANGE};
    if(call(b->fd,VIDIOC_SUBSCRIBE_EVENT,&sub)<0) {close(b->fd);free(b);free(d);return NULL;}
    d->priv=b;d->decode=decode;d->close=close_decoder;
    return d;
}
