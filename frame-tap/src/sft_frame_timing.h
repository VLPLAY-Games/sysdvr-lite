/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_FRAME_TIMING_H
#define SFT_FRAME_TIMING_H
#include <stdint.h>
/* Host CLOCK_MONOTONIC only. USB times are read completions, not device
 * capture/encode timestamps or byte arrival times inside a transfer. */
typedef struct {
    uint64_t usb_first_ns, usb_complete_ns, assembled_ns, enqueued_ns;
    uint64_t dequeued_ns, decode_start_ns, decoded_ns, show_ns;
    uint32_t sequence;
} sft_frame_timing;
enum { SFT_TIMING_STAGES=9 };
static inline int sft_stage_times(const sft_frame_timing *t,uint64_t submit,uint64_t vblank,uint64_t ns[10])
{
    ns[0]=t->usb_first_ns;ns[1]=t->usb_complete_ns;ns[2]=t->assembled_ns;
    ns[3]=t->enqueued_ns;ns[4]=t->dequeued_ns;ns[5]=t->decode_start_ns;
    ns[6]=t->decoded_ns;ns[7]=t->show_ns;ns[8]=submit;ns[9]=vblank;
    if(!ns[0])return 0;
    for(int i=1;i<10;i++)if(ns[i]<ns[i-1])return 0;
    return 1;
}
#endif
