/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "sft_proto.h"
#include <stdlib.h>
#include <string.h>
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (uint16_t)p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
int sft_header_decode(sft_header *h, const uint8_t b[SFT_HEADER_SIZE])
{
    if (memcmp(b, "SFTR", 4)) return -1;
    *h = (sft_header){le16(b+4), le16(b+6), le32(b+8), le32(b+12),
                     le32(b+16), le32(b+20), le32(b+24), le32(b+28)};
    if (h->version != 2 || h->length > SFT_MAX_PAYLOAD) return -1;
    /* Stock module sends an empty hello before any image/status packet. */
    if (!h->length) return !(h->flags & ~SFT_INPUT) && !h->width && !h->height &&
                           !h->age_us && !h->crop && !h->sequence ? 0 : -1;
    if (h->flags & ~(SFT_H264|SFT_KEY|SFT_AUDIO|SFT_STATUS|SFT_CROP|SFT_CROP_MID|SFT_INPUT|SFT_SOURCE_KNOWN|SFT_SOURCE_MENU)) return -1;
    if ((h->flags & SFT_SOURCE_MENU) && !(h->flags & SFT_SOURCE_KNOWN)) return -1;
    if (h->flags & SFT_STATUS)
        return (h->flags & SFT_AUDIO) && !(h->flags & SFT_H264) && h->length <= 4096 ? 0 : -1;
    if (h->flags & SFT_AUDIO)
        return !(h->flags & SFT_H264) && h->width == 48000 && h->height == 2 &&
               !(h->length % 4) && h->length <= 65536 ? 0 : -1;
    if (!(h->flags & SFT_H264) || !h->width || !h->height ||
        h->width > 1920 || h->height > 1088 || (h->width & 1) || (h->height & 1)) return -1;
    if ((h->flags & SFT_CROP_MID) && !(h->flags & SFT_CROP)) return -1;
    if (h->flags & SFT_CROP) {
        unsigned w = h->crop >> 16, ht = h->crop & 65535;
        if (!w || !ht || w > h->width || ht > h->height || (w & 1) || (ht & 1)) return -1;
    }
    return 0;
}
int sft_parser_feed_timed(sft_parser *p, const uint8_t *data, size_t len, uint64_t usb_ns, sft_packet_cb cb, void *ctx)
{
    while (len) {
        if(!p->header_used)p->usb_first_ns=usb_ns;
        p->usb_complete_ns=usb_ns;
        if (p->header_used < SFT_HEADER_SIZE) {
            size_t n = SFT_HEADER_SIZE - p->header_used;
            if (n > len) n = len;
            memcpy(p->header_bytes + p->header_used, data, n);
            p->header_used += n; data += n; len -= n;
            if (p->header_used != SFT_HEADER_SIZE) continue;
            if (sft_header_decode(&p->header, p->header_bytes)) return -1;
            if (p->capacity < p->header.length) {
                uint8_t *q = realloc(p->payload, p->header.length);
                if (!q) return -1;
                p->payload = q; p->capacity = p->header.length;
            }
        }
        size_t n = p->header.length - p->payload_used;
        if (n > len) n = len;
        if (n) memcpy(p->payload + p->payload_used, data, n);
        p->payload_used += n; data += n; len -= n;
        if (p->payload_used == p->header.length) {
            int rc = cb(ctx, &p->header, p->payload);
            p->header_used = p->payload_used = 0;
            if (rc) return rc;
        }
    }
    return 0;
}
int sft_parser_feed(sft_parser *p,const uint8_t *data,size_t len,sft_packet_cb cb,void *ctx)
{
    return sft_parser_feed_timed(p,data,len,0,cb,ctx);
}
void sft_parser_destroy(sft_parser *p) { free(p->payload); memset(p, 0, sizeof *p); }
