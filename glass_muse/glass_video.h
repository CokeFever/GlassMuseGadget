#ifndef GLASS_VIDEO_H
#define GLASS_VIDEO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GLASS_VIDEO_CODEC_NONE 0
#define GLASS_VIDEO_CODEC_H264 1 /* xplat/tinyh264 */
#define GLASS_VIDEO_CODEC_VP8  2 /* xplat/libvpx_vp8 */

/* Initialize both tinyh264 and libvpx_vp8 decoders. */
int glass_video_init(void);
void glass_video_close(void);

/* Start/stop a video stream (frames follow protocols/VIDEO.md 8-byte 'V' header). */
int glass_video_start(uint8_t codec);
void glass_video_feed(const uint8_t *data, size_t len);
void glass_video_stop(void);

bool glass_video_is_active(void);
uint8_t glass_video_codec(void);
uint32_t glass_video_decoded_frames(void);
uint32_t glass_video_received_bytes(void);

#endif
