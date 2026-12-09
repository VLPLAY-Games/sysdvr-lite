/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SFT_PROTO_H
#define SFT_PROTO_H
#include <stddef.h>
#include <stdint.h>
#define SFT_HEADER_SIZE 32u
#define SFT_MAX_PAYLOAD (4u * 1024u * 1024u)
#define SFT_H264 2u
#define SFT_KEY 4u
#define SFT_AUDIO 8u
#define SFT_STATUS 16u
#define SFT_CROP 32u
#define SFT_CROP_MID 64u
#define SFT_INPUT 128u
#define SFT_SOURCE_KNOWN 256u
#define SFT_SOURCE_MENU 512u
typedef struct {
    uint16_t version, flags;
    uint32_t width, height, age_us, length, crop, sequence;
} sft_header;
typedef int (*sft_packet_cb)(void *, const sft_header *, const uint8_t *);
typedef struct {
    uint8_t header_bytes[SFT_HEADER_SIZE];
    size_t header_used, payload_used, capacity;
    uint8_t *payload;
    sft_header header;
    uint64_t usb_first_ns, usb_complete_ns; /* completion times of contributing host reads */
} sft_parser;
/* Fail closed on invalid framing. Never scan compressed/PCM data for magic. */
int sft_header_decode(sft_header *, const uint8_t bytes[SFT_HEADER_SIZE]);
int sft_parser_feed(sft_parser *, const uint8_t *, size_t, sft_packet_cb, void *);
int sft_parser_feed_timed(sft_parser *, const uint8_t *, size_t, uint64_t usb_complete_ns, sft_packet_cb, void *);
void sft_parser_destroy(sft_parser *);
#endif
