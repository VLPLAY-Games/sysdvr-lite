#include "../src/sink_drm.c"
#include <assert.h>
static int reject_mode,reject_flip;
static unsigned flips;
static int have_direct;
nv12_scanout *nv12_scanout_new(int fd,unsigned crtc,int w,int h){(void)fd;(void)crtc;(void)w;(void)h;return have_direct?(nv12_scanout *)1:NULL;}

static int reject_direct, direct_calls;
int nv12_scanout_show(nv12_scanout *p,const frame *f,uint64_t *tick){(void)p;(void)f;*tick=0;direct_calls++;return reject_direct?-1:0;}
uint64_t nv12_scanout_submit_ns(const nv12_scanout *p){(void)p;return 0;}
int nv12_scanout_clear(nv12_scanout *p){(void)p;return 0;}
void nv12_scanout_free(nv12_scanout *p){(void)p;}
hdmi_warning hdmi_audio_warning(void){return HDMI_WARNING_NONE;}
int hdmi_audio_overlay_visible(hdmi_warning_timer *t,hdmi_warning w,uint64_t ns){(void)t;(void)w;(void)ns;return 0;}
void hdmi_warning_draw(uint8_t *px,int w,int h,unsigned pitch,hdmi_warning warning){(void)px;(void)w;(void)h;(void)pitch;(void)warning;}
int __wrap_drmModeSetCrtc(int fd,uint32_t crtc,uint32_t fb,uint32_t x,uint32_t y,uint32_t *conns,int count,drmModeModeInfoPtr mode){(void)fd;(void)crtc;(void)fb;(void)x;(void)y;(void)conns;(void)count;(void)mode;return reject_mode?-1:0;}
int __wrap_drmIsMaster(int fd){(void)fd;return 1;}
int __wrap_drmModePageFlip(int fd,uint32_t crtc,uint32_t fb,uint32_t flags,void *data){(void)fd;(void)crtc;(void)fb;(void)flags;(void)data;flips++;return reject_flip?-1:0;}
void status_led_frame(void){}
int main(void){unsetenv("SYSDVR_DOCK_HANDOFF");drm d={.first=1};frame f={.recv_ns=123};dbuf b={.fb=17};
reject_mode=1;assert(gpu_present(&d,&b,&f));assert(d.first==1 && d.back==0 && d.video_error && !d.flip_pending && !flips);
d.video_error=0;reject_mode=0;assert(!gpu_present(&d,&b,&f));assert(!d.first && d.back==1 && !d.video_error);
reject_flip=1;assert(gpu_present(&d,&b,&f));assert(d.back==1 && d.video_error && !d.flip_pending && flips==1);
reject_flip=0;d.video_error=0;assert(!gpu_present(&d,&b,&f));assert(d.back==0 && !d.video_error && d.flip_pending && flips==2);
setenv("SFT_DIRECT_NV12","1",1);setenv("SYSDVR_NOGL","1",1);
drm lazy={0};sink output={.priv=&lazy};have_direct=1;
warmup(&output);assert(lazy.direct && !lazy.gl_tried && video_ready(&output));
/* Actual direct submission also bypasses GPU; failed commit reaches lazy
 * GPU setup and fails closed when GPU was deliberately disabled. */
show_locked(&output,&f);assert(direct_calls==1 && !lazy.gl_tried && lazy.diagnostic_mode==2);
reject_direct=1;show_locked(&output,&f);
assert(direct_calls==2 && lazy.gl_tried && !lazy.direct && lazy.video_error && !video_ready(&output));
drm absent={0};output.priv=&absent;have_direct=0;
warmup(&output);assert(absent.gl_tried && !video_ready(&output));
drm gpu={0};output.priv=&gpu;setenv("SFT_DIRECT_NV12","0",1);
warmup(&output);assert(gpu.gl_tried && !gpu.direct_tried);
return 0;}
