/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_SINK_NV12_H
#define SFT_SINK_NV12_H
#include "decoder.h"
typedef struct nv12_scanout nv12_scanout;
/* Optional atomic overlay path. NULL means driver capability is unavailable. */
nv12_scanout *nv12_scanout_new(int fd, unsigned crtc, int width, int height);
int nv12_scanout_show(nv12_scanout *p, const frame *f, uint64_t *vblank_ns);
int nv12_scanout_clear(nv12_scanout *p);
void nv12_scanout_free(nv12_scanout *p);
#endif
