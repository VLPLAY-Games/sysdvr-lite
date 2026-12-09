#include "h264_parse.h"
#include <assert.h>
#include <string.h>
/* Make headers with boundary values, rather than assuming arbitrary fuzz bytes
 * reach a particular field. Escape RBSP so long Exp-Golomb values survive. */
typedef struct { unsigned char data[512]; unsigned bits; } writer;
static void bit(writer *w,unsigned n){if(n)w->data[w->bits/8]|=1u<<(7-w->bits%8);w->bits++;}
static void bits(writer *w,unsigned n,unsigned count){while(count)bit(w,(n>>--count)&1);}
static void ue(writer *w,unsigned n){unsigned v=n+1,k=0;for(unsigned t=v;t>1;t>>=1)k++;for(unsigned i=0;i<k;i++)bit(w,0);bits(w,v,k+1);}
static size_t nal(writer *w,unsigned char *out,unsigned type){bit(w,1);while(w->bits%8)bit(w,0);size_t n=1;unsigned zeros=0;out[0]=(unsigned char)type;for(unsigned i=0;i<w->bits/8;i++){unsigned v=w->data[i];if(zeros>=2 && v<=3){out[n++]=3;zeros=0;}out[n++]=(unsigned char)v;zeros=v==0?zeros+1:0;}return n;}
static size_t sps(unsigned char *out,unsigned id,unsigned fn,unsigned poc,unsigned refs,unsigned width,unsigned height){writer w={0};bits(&w,66,8);bits(&w,0,8);bits(&w,31,8);ue(&w,id);ue(&w,fn);ue(&w,0);ue(&w,poc);ue(&w,refs);bit(&w,0);ue(&w,width);ue(&w,height);bit(&w,1);bit(&w,1);bit(&w,0);bit(&w,0);return nal(&w,out,0x67);}
static size_t pps(unsigned char *out,unsigned id,unsigned sid,unsigned refs){writer w={0};ue(&w,id);ue(&w,sid);bit(&w,0);bit(&w,0);ue(&w,0);ue(&w,refs);ue(&w,0);bit(&w,0);bits(&w,0,2);ue(&w,0);ue(&w,0);ue(&w,0);bit(&w,1);bit(&w,0);bit(&w,0);return nal(&w,out,0x68);}
int main(void){unsigned char data[1024];h264_sps s;h264_pps p;
#define SPS(id,fn,poc,refs,w,h) h264_parse_sps(data,sps(data,id,fn,poc,refs,w,h),&s)
#define PPS(id,sid,refs) h264_parse_pps(data,pps(data,id,sid,refs),&p)
assert(!SPS(0,0,0,4,119,67));assert(s.width==1920 && s.height==1088);
assert(!SPS(31,12,12,16,79,44));assert(s.log2_max_frame_num==16);
assert(SPS(32,0,0,4,119,67));assert(SPS(256,0,0,4,119,67));
assert(SPS(0,13,0,4,119,67));assert(SPS(0,28,0,4,119,67));assert(SPS(0,256,0,4,119,67));
assert(SPS(0,0,13,4,119,67));assert(SPS(0,0,0,17,119,67));assert(SPS(0,0,0,256,119,67));
assert(SPS(0,0,0,4,120,67));assert(SPS(0,0,0,4,65536,67));assert(SPS(0,0,0,4,119,68));
assert(!PPS(255,31,31));assert(p.pps_id==255 && p.sps_id==31);
assert(PPS(256,0,0));assert(PPS(0,32,0));assert(PPS(0,256,0));assert(PPS(0,0,32));assert(PPS(0,0,256));
/* Both regressions from the audit, plus truncated/empty headers. */
unsigned char badpps[]={104,0,128,206,60,128}, badsps[]={103,66,0,31,135,90,1,224,8,153};
assert(h264_parse_pps(badpps,sizeof badpps,&p));assert(h264_parse_sps(badsps,sizeof badsps,&s));
assert(h264_parse_sps(data,0,&s));assert(h264_parse_pps(data,0,&p));
h264_slice slice;h264_pps table[256]={0};assert(h264_parse_slice(data,0,&s,table,&slice));
for(size_t n=0;n<3;n++)assert(h264_parse_pps(badpps,n,&p));
return 0;}
