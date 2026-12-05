/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "sft_proto.h"
#include <libusb.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static volatile sig_atomic_t stop;
static void interrupted(int sig) { (void)sig; stop = 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
typedef struct {
    FILE *record,*timing;
    unsigned video,audio,status,samples,lost_samples; uint64_t bytes;
    struct { double at; uint32_t seq,bytes; } sample[8192];
} stats;
static int packet(void *ctx, const sft_header *h, const uint8_t *p)
{
    stats *s = ctx;
    s->bytes += h->length;
    if (!h->length) { fprintf(stderr,"Frame Tap hello\n"); return 0; }
    if (h->flags & SFT_STATUS) {
        s->status++;
        fprintf(stderr, "status packet: %u bytes\n", h->length);
    } else if (h->flags & SFT_AUDIO) {
        s->audio++;
        if(s->timing) {
            if(s->samples<8192) {
                unsigned i=s->samples++;
                s->sample[i].at=now();s->sample[i].seq=h->sequence;s->sample[i].bytes=h->length;
            } else s->lost_samples++;
        }
    }
    else {
        if (!s->video) fprintf(stderr, "H264: %ux%u, age=%uus, key=%d\n", h->width,h->height,h->age_us,!!(h->flags&SFT_KEY));
        s->video++;
    }
    (void)p;
    return 0;
}
int main(int argc, char **argv)
{
    const char *file = NULL, *output = NULL, *timing = NULL;
    double seconds = 60;
    for (int i=1; i<argc; i++) {
        if (!strcmp(argv[i], "--file") && i+1<argc) file=argv[++i];
        else if (!strcmp(argv[i], "--record") && i+1<argc) output=argv[++i];
        else if (!strcmp(argv[i], "--timing") && i+1<argc) timing=argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i+1<argc) { char *end; seconds=strtod(argv[++i], &end); if (*end || !(seconds>0 && seconds<=3600)) return 2; }
        else { fprintf(stderr,"usage: %s [--file capture.sftr] [--record capture.sftr] [--seconds 60] [--timing audio.csv]\n",argv[0]); return 2; }
    }
    signal(SIGINT,interrupted); signal(SIGTERM,interrupted);
    stats s={0}; sft_parser parser={0};
    libusb_context *usb=NULL; libusb_device_handle *dev=NULL;
    FILE *in=NULL; int result=0, claimed=0;
    if (file && !(in=fopen(file,"rb"))) { perror(file); return 1; }
    if (output && !(s.record=fopen(output,"wbx"))) { perror(output); if(in)fclose(in); return 1; }
    if(timing && !(s.timing=fopen(timing,"wx"))){perror(timing);result=1;goto done;}
    if (!in) {
        if (libusb_init(&usb)) { result=1; goto done; }
        dev=libusb_open_device_with_vid_pid(usb,0x1209,0x5f1e);
        if (!dev) { fprintf(stderr,"Frame Tap USB device 1209:5f1e not found\n"); result=3; goto done; }
        /* Do not detach unrelated drivers or reset the USB device/controller. */
        int r=libusb_claim_interface(dev,0);
        if(r) { fprintf(stderr,"claim interface: %s\n",libusb_error_name(r)); result=1; goto done; }
        claimed=1;
    }
    double start=now(), next_key=start; unsigned tries=0;
    uint8_t data[SFT_USB_READ_SIZE];
    while (!stop && now()-start<seconds) {
        if (dev && tries<14 && now()>=next_key) {
            unsigned char key[]="SFTKSFTM"; int sent=0;
            int r=libusb_bulk_transfer(dev,0x01,key,8,&sent,20);
            tries++; next_key=now()+0.15;
            if (!r && sent==8) tries=14;
        }
        int got=0, r=0;
        if (in) { got=(int)fread(data,1,sizeof data,in); if(!got) { if(ferror(in))result=1; break; } }
        else r=libusb_bulk_transfer(dev,0x81,data,sizeof data,&got,100);
        /* A timeout may deliver useful bytes. Preserve partial packets across calls. */
        if (r && r!=LIBUSB_ERROR_TIMEOUT) { fprintf(stderr,"USB read: %s\n",libusb_error_name(r)); result=1; break; }
        if (got && s.record && fwrite(data,1,(size_t)got,s.record)!=(size_t)got) { perror("record"); result=1; break; }
        if (got && sft_parser_feed(&parser,data,(size_t)got,packet,&s)) { fprintf(stderr,"invalid/unsupported SFTR framing\n"); result=1; break; }
    }
    if (in && (parser.header_used || parser.payload_used)) { fprintf(stderr,"truncated SFTR file\n"); result=1; }
    fprintf(stderr,"video=%u audio=%u status=%u payload_bytes=%llu seconds=%.3f\n",s.video,s.audio,s.status,(unsigned long long)s.bytes,now()-start);
done:
    if (claimed) { unsigned char bye[]="SFTQ"; int sent=0; libusb_bulk_transfer(dev,0x01,bye,4,&sent,20); libusb_release_interface(dev,0); }
    if(dev)libusb_close(dev);
    if(usb)libusb_exit(usb);
    if(in)fclose(in);
    if(s.record) {
        /* Stop on a whole packet, even if the time limit hit after its header. */
        off_t partial = (off_t)(parser.header_used + parser.payload_used);
        if (fflush(s.record)) result=1;
        off_t end=ftello(s.record);
        if (end<partial || ftruncate(fileno(s.record),end-partial)) result=1;
        if(fclose(s.record))result=1;
    }
    if(s.timing) {
        fprintf(s.timing,"sequence,bytes,arrival_monotonic_s\n");
        for(unsigned i=0;i<s.samples;i++)
            if(fprintf(s.timing,"%u,%u,%.9f\n",s.sample[i].seq,s.sample[i].bytes,s.sample[i].at)<0)result=1;
        if(fclose(s.timing))result=1;
        if(s.lost_samples){fprintf(stderr,"timing samples lost=%u\n",s.lost_samples);result=1;}
    }
    sft_parser_destroy(&parser);
    return result;
}
