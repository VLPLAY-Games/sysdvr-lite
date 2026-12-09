/* Static common waiting screen. No USB, decode, audio playback or GPU warmup. */
#define _POSIX_C_SOURCE 200809L
#include "sink.h"
#include "dock_notify.h"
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
#include <glob.h>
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
    if(var.bits_per_pixel!=32 || var.red.offset!=16 || var.green.offset!=8 || var.blue.offset!=0 ||
       var.xres<640 || var.xres>4096 || var.yres<480 || var.yres>2160 ||
       var.xoffset || var.yoffset || fix.line_length<var.xres*4 ||
       (uint64_t)fix.line_length*var.yres>fix.smem_len)goto done;
    size_t bytes=(size_t)fix.line_length*var.yres;
    void *pixels=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(pixels==MAP_FAILED)goto done;
    hdmi_audio_enable(1);
    waiting_screen_draw(pixels,(int)var.xres,(int)var.yres,fix.line_length,
                        "v4l2","plughw:CARD=HDMI,DEV=0",0,
                        getenv("SFT_DIRECT_NV12") && !strcmp(getenv("SFT_DIRECT_NV12"),"1"),
                        0,0,-1,hdmi_audio_warning(),SYSDVR_VERSION);
    munmap(pixels,bytes);
    fprintf(stderr,"waiting: console fallback prepared %ux%u\n",var.xres,var.yres);
    result=0;
done:
    close(fd);return result;
}
/* A headless waiting service is healthy only if DRM sysfs confirms that
 * connectors exist but none is connected. Do not mask allocation/open errors. */
static int headless(void) {
    glob_t paths={0};int seen=0,connected=0;
    if(!glob("/sys/class/drm/card*-HDMI-A-*/status",0,NULL,&paths)) {
        for(size_t i=0;i<paths.gl_pathc;i++) {
            FILE *file=fopen(paths.gl_pathv[i],"r");char status[32];
            if(!file)continue;
            if(fgets(status,sizeof status,file)){seen=1;if(!strncmp(status,"connected",9))connected=1;}
            fclose(file);
        }
    }
    globfree(&paths);return seen && !connected;
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--console-background"))return console_background();

    signal(SIGINT,interrupted);signal(SIGTERM,interrupted);
    status_led_start();hdmi_audio_enable(1);
    sink *screen=NULL;
    while(!stop) {
        status_led_waiting();
        if(!screen && headless())dock_notify_ready();
        if(!screen)screen=sink_drm_new(NULL,1920,1080,1);
        if(screen && !screen->present(screen)){dock_notify_ready();screen->close(screen);free(screen);screen=NULL;}
        if(screen)screen->waiting(screen,"v4l2","plughw:CARD=HDMI,DEV=0",0);
        struct timespec delay={screen?0:1,screen?500000000:0};nanosleep(&delay,NULL);
    }
    if(screen){screen->close(screen);free(screen);}return 0;
}
