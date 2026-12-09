/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_SINK_NV12_H
#define SFT_SINK_NV12_H
#include "decoder.h"
typedef struct nv12_scanout nv12_scanout;
/* Optional atomic overlay path. NULL means driver capability is unavailable. */
nv12_scanout *nv12_scanout_new(int fd, unsigned crtc, int width, int height);
/* Validate buffer/geometry without changing the active plane. */
int nv12_scanout_test(nv12_scanout *p, const frame *f);
uint64_t nv12_scanout_submit_ns(const nv12_scanout *p);
int nv12_scanout_show(nv12_scanout *p, const frame *f, uint64_t *vblank_ns);
/* Retire scanout, release its decoder lease, then invalidate all cached imports.
 * Must succeed before decoder teardown; failure leaves its lease/cache intact. */
int nv12_scanout_clear(nv12_scanout *p);
void nv12_scanout_free(nv12_scanout *p);
#endif
