/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_SINK_PARALLEL_H
#define SFT_SINK_PARALLEL_H
#include "sink.h"
typedef sink *(*sink_factory)(void *ctx);
/* Own the real sink on one rendering thread. One latest decoded frame may wait;
 * synchronous control barriers release every old-generation frame before reset. */
sink *sink_parallel_wrap(sink_factory factory, void *ctx);
/* Diagnostic A/B: wait for render completion without restarting USB or EGL. */
void sink_parallel_set_serialized(sink *s,int serialized);
sink *sink_parallel_drm_new(const char *dev, int width, int height, int scale);
#endif
