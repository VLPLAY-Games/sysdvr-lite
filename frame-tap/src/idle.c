/* Static common waiting screen. No USB, decode, audio playback or GPU warmup. */
#define _POSIX_C_SOURCE 200809L
#include "sink.h"
#include "status_led.h"
#include "hdmi_audio.h"
#include <signal.h>
#include <stdlib.h>
#include <time.h>
static volatile sig_atomic_t stop;
static void interrupted(int signal_number) { (void)signal_number; stop=1; }
int main(void) {
    signal(SIGINT,interrupted);signal(SIGTERM,interrupted);
    status_led_start();hdmi_audio_enable(1);
    sink *screen=NULL;
    while(!stop) {
        status_led_waiting();
        if(!screen)screen=sink_drm_new(NULL,1920,1080,1);
        if(screen && !screen->present(screen)){screen->close(screen);free(screen);screen=NULL;}
        if(screen)screen->waiting(screen,"v4l2","plughw:CARD=HDMI,DEV=0",0);
        struct timespec delay={screen?0:1,screen?500000000:0};nanosleep(&delay,NULL);
    }
    if(screen){screen->close(screen);free(screen);}return 0;
}
