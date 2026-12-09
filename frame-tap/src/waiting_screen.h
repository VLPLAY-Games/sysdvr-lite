#ifndef WAITING_SCREEN_H
#define WAITING_SCREEN_H
#include "hdmi_audio.h"
/* EDID availability: -1 not checked yet, 0 missing/invalid, 1 valid.
 * refresh_hz describes the active HDMI mode, not the source stream.
 * Static XRGB8888 panel. Render once per state change; KMS keeps scanning it out. */
void waiting_screen_draw(uint8_t *pixels, int width, int height, unsigned pitch,
                         const char *decoder, const char *audio, int gpu, int nv12, int game_missing,
                         double refresh_hz, int edid_available,
                         hdmi_warning warning, const char *version);
#endif
