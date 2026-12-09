#include "../src/sink_drm.c"
#include <assert.h>
static int reject_mode,reject_flip;
static unsigned flips;
int __wrap_drmModeSetCrtc(int fd,uint32_t crtc,uint32_t fb,uint32_t x,uint32_t y,uint32_t *conns,int count,drmModeModeInfoPtr mode){(void)fd;(void)crtc;(void)fb;(void)x;(void)y;(void)conns;(void)count;(void)mode;return reject_mode?-1:0;}
int __wrap_drmIsMaster(int fd){(void)fd;return 1;}
int __wrap_drmModePageFlip(int fd,uint32_t crtc,uint32_t fb,uint32_t flags,void *data){(void)fd;(void)crtc;(void)fb;(void)flags;(void)data;flips++;return reject_flip?-1:0;}
void status_led_frame(void){}
int main(void){unsetenv("SYSDVR_DOCK_HANDOFF");drm d={.first=1};frame f={.recv_ns=123};dbuf b={.fb=17};
reject_mode=1;assert(gpu_present(&d,&b,&f));assert(d.first==1 && d.back==0 && d.video_error && !d.flip_pending && !flips);
d.video_error=0;reject_mode=0;assert(!gpu_present(&d,&b,&f));assert(!d.first && d.back==1 && !d.video_error);
reject_flip=1;assert(gpu_present(&d,&b,&f));assert(d.back==1 && d.video_error && !d.flip_pending && flips==1);
reject_flip=0;d.video_error=0;assert(!gpu_present(&d,&b,&f));assert(d.back==0 && !d.video_error && d.flip_pending && flips==2);
return 0;}
