/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sft_proto.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void put32(uint8_t *p,uint32_t n) { for(int i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8)); }
static void header(uint8_t *b,unsigned flags,unsigned len) {
    memset(b,0,32); memcpy(b,"SFTR",4); b[4]=2; b[6]=(uint8_t)flags; b[7]=(uint8_t)(flags>>8);
    put32(b+8,flags&SFT_AUDIO?48000:1920); put32(b+12,flags&SFT_AUDIO?2:1080); put32(b+20,len);
}
static unsigned count;
static int accept(void *ctx,const sft_header *h,const uint8_t *p) {
    (void)ctx; for(unsigned i=0;i<h->length;i++)assert(p[i]==(uint8_t)i);
    count++; return 0;
}
static int timed_accept(void *ctx,const sft_header *h,const uint8_t *data) {
    sft_parser *p=ctx;(void)h;(void)data;
    assert(p->usb_first_ns==(count?300:100));assert(p->usb_complete_ns==300);
    count++;return 0;
}
int main(void) {
    const unsigned lens[]={512,4096,0x220000,192};
    size_t total=0; for(unsigned i=0;i<4;i++)total+=32+lens[i];
    uint8_t *stream=malloc(total); assert(stream); size_t pos=0;
    for(unsigned i=0;i<4;i++) { header(stream+pos,i==3?SFT_AUDIO:SFT_H264|SFT_KEY,lens[i]); pos+=32;
        for(unsigned j=0;j<lens[i];j++)stream[pos++]=(uint8_t)j; }
    const size_t chunks[]={1,31,32,511,512,513,262144,4194304};
    for(unsigned c=0;c<sizeof chunks/sizeof *chunks;c++) {
        sft_parser p={0}; count=0;
        for(pos=0;pos<total;) { size_t n=total-pos; if(n>chunks[c])n=chunks[c]; assert(!sft_parser_feed(&p,stream+pos,n,accept,NULL)); pos+=n; }
        assert(count==4 && !p.header_used && !p.payload_used); sft_parser_destroy(&p);
    }
    uint8_t b[32]; sft_header h;
    header(b,SFT_H264,1); assert(!sft_header_decode(&h,b)); b[0]='X'; assert(sft_header_decode(&h,b));
    header(b,SFT_H264,SFT_MAX_PAYLOAD+1); assert(sft_header_decode(&h,b));
    header(b,SFT_H264,0); assert(sft_header_decode(&h,b));
    header(b,SFT_AUDIO,3); assert(sft_header_decode(&h,b));
    header(b,SFT_H264|SFT_CROP,4); put32(b+24,(1922u<<16)|1080); assert(sft_header_decode(&h,b));
    header(b,SFT_H264,4); b[4]=3; assert(sft_header_decode(&h,b));
    header(b,SFT_AUDIO|SFT_STATUS,192); put32(b+8,0); assert(!sft_header_decode(&h,b));
    memset(b,0,sizeof b); memcpy(b,"SFTR",4); b[4]=2;
    assert(!sft_header_decode(&h,b));
    sft_parser empty={0}; count=0;
    assert(!sft_parser_feed(&empty,b,sizeof b,accept,NULL)); assert(count==1);
    b[6]=SFT_INPUT; assert(!sft_header_decode(&h,b));
    sft_parser_destroy(&empty);
    header(b,SFT_AUDIO|SFT_SOURCE_KNOWN|SFT_SOURCE_MENU,4096);
    assert(!sft_header_decode(&h,b));assert(h.flags&SFT_SOURCE_MENU);
    header(b,SFT_AUDIO|SFT_SOURCE_MENU,4096);assert(sft_header_decode(&h,b));
    header(b,SFT_H264|SFT_SOURCE_KNOWN,4096);assert(!sft_header_decode(&h,b));
    /* A split packet retains the first read completion; all packets that end
     * in one read share that completion even when callbacks take time. */
    uint8_t timed[72]={0};header(timed,SFT_H264,4);header(timed+36,SFT_H264,4);
    sft_parser t={0};count=0;
    assert(!sft_parser_feed_timed(&t,timed,10,100,timed_accept,&t));
    assert(!sft_parser_feed_timed(&t,timed+10,20,200,timed_accept,&t));
    assert(!sft_parser_feed_timed(&t,timed+30,sizeof timed-30,300,timed_accept,&t));
    assert(count==2);sft_parser_destroy(&t);
    free(stream); puts("SFTR protocol tests passed"); return 0;
}
