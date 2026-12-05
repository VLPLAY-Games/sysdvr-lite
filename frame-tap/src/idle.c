/* Static common waiting screen. No USB, decode, audio playback or GPU warmup. */
#define _POSIX_C_SOURCE 200809L
#include "sink.h"
#include "status_led.h"
#include "hdmi_audio.h"
#include "waiting_screen.h"
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <stdlib.h>
#include <time.h>
static const char *audio_device(void) {
    const char *value=getenv("SYSDVR_AUDIO_DEVICE");
    return value && *value ? value : "plughw:CARD=HDMI,DEV=0";
}
static volatile sig_atomic_t stop;
static void interrupted(int signal_number) { (void)signal_number; stop=1; }
/* Seed fbdev's fallback scanout before workers acquire DRM. KD_GRAPHICS in
 * the manager prevents fbcon from repainting text into it during handoffs. */
static int console_background(void) {
    int fd=open("/dev/fb0",O_RDWR|O_CLOEXEC);
    if(fd<0){perror("waiting: open fb0");return 1;}
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
    int result=1;
    if(ioctl(fd,FBIOGET_FSCREENINFO,&fix)<0 || ioctl(fd,FBIOGET_VSCREENINFO,&var)<0)goto done;
    const int rgb565=var.bits_per_pixel==16 && var.red.offset==11 && var.red.length==5 &&
                     var.green.offset==5 && var.green.length==6 && var.blue.offset==0 && var.blue.length==5;
    const int rgb32=var.bits_per_pixel==32 && var.red.offset==16 && var.green.offset==8 && var.blue.offset==0;
    if((!rgb32 && !rgb565) ||
       var.xres<640 || var.xres>4096 || var.yres<480 || var.yres>2160 ||
       var.xoffset || var.yoffset || fix.line_length<var.xres*(var.bits_per_pixel/8) ||
       (uint64_t)fix.line_length*var.yres>fix.smem_len)goto done;
    size_t bytes=(size_t)fix.line_length*var.yres;
    void *pixels=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(pixels==MAP_FAILED)goto done;
    void *render=rgb565?malloc((size_t)var.xres*var.yres*4):pixels;
    if(!render){munmap(pixels,bytes);goto done;}
    hdmi_audio_enable(1);
    waiting_screen_draw(render,(int)var.xres,(int)var.yres,rgb565?var.xres*4:fix.line_length,
                        "v4l2",audio_device(),0,0,hdmi_audio_warning(),SYSDVR_VERSION);
    if(rgb565){
        const uint32_t *src=render;
        for(unsigned y=0;y<var.yres;y++){
            uint16_t *dst=(uint16_t *)((unsigned char *)pixels+y*fix.line_length);
            for(unsigned x=0;x<var.xres;x++){
                uint32_t c=src[(size_t)y*var.xres+x];
                dst[x]=(uint16_t)(((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&0x001f));
            }
        }
        free(render);
    }
    munmap(pixels,bytes);
    fprintf(stderr,"waiting: console fallback prepared %ux%u\n",var.xres,var.yres);
    result=0;
done:
    close(fd);return result;
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--console-background"))return console_background();

    signal(SIGINT,interrupted);signal(SIGTERM,interrupted);
    status_led_start();hdmi_audio_enable(1);
    sink *screen=NULL;
    while(!stop) {
        status_led_waiting();
        if(!screen)screen=sink_drm_new(NULL,1920,1080,1);
        if(screen && !screen->present(screen)){screen->close(screen);free(screen);screen=NULL;}
        if(screen)screen->waiting(screen,"v4l2",audio_device(),0);
        struct timespec delay={screen?0:1,screen?500000000:0};nanosleep(&delay,NULL);
    }
    if(screen){screen->close(screen);free(screen);}return 0;
}
