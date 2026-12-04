/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sft_proto.h"
#include "decoder.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef struct { decoder *dec; unsigned frames, skipped; int ready; } session;
static void decoded(void *ctx, const frame *f) {
    session *s=ctx;
    if (!s->frames) fprintf(stderr,"decoded NV12: coded=%dx%d stride=%d dmabuf=%d\n",f->width,f->height,f->stride[0],f->dmabuf_fd>=0);
    s->frames++;
}
static int packet(void *ctx,const sft_header *h,const uint8_t *p) {
    session *s=ctx;
    if (!(h->flags&SFT_H264))return 0;
    if (!s->ready && !(h->flags&SFT_KEY)) { s->skipped++; return 0; }
    s->ready=1;
    return s->dec->decode(s->dec,p,h->length,h->sequence);
}
int main(int argc,char **argv) {
    if(argc!=2) { fprintf(stderr,"usage: %s capture.sftr (hardware decoder validation, no HDMI/audio)\n",argv[0]); return 2; }
    FILE *in=fopen(argv[1],"rb"); if(!in){perror(argv[1]);return 1;}
    session s={0}; decoder_opts opts={.device=getenv("SYSDVR_VIDEO_DEVICE")};
    s.dec=decoder_v4l2_new(&opts);
    if(!s.dec){fclose(in);return 1;}
    s.dec->cb=decoded; s.dec->cb_ctx=&s;
    sft_parser parser={0}; uint8_t buf[65536]; size_t n; int rc=0;
    while((n=fread(buf,1,sizeof buf,in))) if(sft_parser_feed(&parser,buf,n,packet,&s)){rc=1;break;}
    if(ferror(in)||parser.header_used||parser.payload_used||!s.frames)rc=1;
    fprintf(stderr,"decoded=%u skipped_before_IDR=%u result=%s\n",s.frames,s.skipped,rc?"failed":"ok");
    sft_parser_destroy(&parser); fclose(in); s.dec->close(s.dec); free(s.dec); return rc;
}
