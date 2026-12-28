/*
 * glass_video.c: Official Muse Gadget video decoder pipeline
 * Integrates:
 *   - xplat/tinyh264 (AOSP h264bsd constrained baseline H.264 decoder)
 *   - xplat/libvpx_vp8 (trimmed libvpx VP8 decoder)
 *
 * Parses protocols/VIDEO.md 8-byte frame header ('V', flags, seq u16 LE, len u32 LE)
 * and forwards compact RGB565 frames over UDP 127.0.0.1:49997 to MuseAvatar.apk.
 */

#include "glass_video.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "h264bsd_decoder.h"
#include "vpx/vp8dx.h"
#include "vpx/vpx_decoder.h"

#define VIDEO_HDR_MAGIC     0x56 /* 'V' */
#define VIDEO_HDR_SIZE      8
#define VIDEO_MAX_AU_SIZE   (64 * 1024)
#define VIDEO_UDP_PORT      49997
#define VIDEO_OUT_MAX_W     160
#define VIDEO_OUT_MAX_H     120

static bool g_inited = false;
static bool g_active = false;
static uint8_t g_codec = GLASS_VIDEO_CODEC_NONE;
static uint32_t g_decoded_frames = 0;
static uint32_t g_rx_bytes = 0;

/* H.264 (tinyh264) */
static storage_t g_h264;
static bool g_h264_ready = false;

/* VP8 (libvpx_vp8) */
static vpx_codec_ctx_t g_vp8;
static bool g_vp8_ready = false;

/* Frame reassembly buffer for protocols/VIDEO.md framing */
static uint8_t g_rx_buf[VIDEO_MAX_AU_SIZE + VIDEO_HDR_SIZE];
static size_t g_rx_len = 0;

/* UDP sender to MuseAvatar.apk */
static int g_vid_udp_fd = -1;
static struct sockaddr_in g_vid_udp_addr;

static inline uint8_t clamp_u8(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static void send_yuv420_udp(const uint8_t *y, const uint8_t *u, const uint8_t *v,
                            int w, int h, int stride_y, int stride_uv) {
    if (w <= 0 || h <= 0 || !y || !u || !v) return;
    if (g_vid_udp_fd < 0) {
        g_vid_udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
        memset(&g_vid_udp_addr, 0, sizeof(g_vid_udp_addr));
        g_vid_udp_addr.sin_family = AF_INET;
        g_vid_udp_addr.sin_port = htons(VIDEO_UDP_PORT);
        g_vid_udp_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }
    if (g_vid_udp_fd < 0) return;

    /* Downscale to fit inside a single UDP datagram (RGB565) */
    int out_w = w;
    int out_h = h;
    if (out_w > VIDEO_OUT_MAX_W) {
        out_h = (out_h * VIDEO_OUT_MAX_W) / out_w;
        out_w = VIDEO_OUT_MAX_W;
    }
    if (out_h > VIDEO_OUT_MAX_H) {
        out_w = (out_w * VIDEO_OUT_MAX_H) / out_h;
        out_h = VIDEO_OUT_MAX_H;
    }
    if (out_w < 16 || out_h < 16) return;

    /* Header: 'V','R', w(u16 LE), h(u16 LE), seq(u16 LE) + RGB565 pixels */
    size_t pix_bytes = (size_t)out_w * (size_t)out_h * 2;
    if (pix_bytes + 8 > 60000) return;

    uint8_t *pkt = (uint8_t *)malloc(pix_bytes + 8);
    if (!pkt) return;
    pkt[0] = 'V';
    pkt[1] = 'R';
    pkt[2] = (uint8_t)(out_w & 0xff);
    pkt[3] = (uint8_t)((out_w >> 8) & 0xff);
    pkt[4] = (uint8_t)(out_h & 0xff);
    pkt[5] = (uint8_t)((out_h >> 8) & 0xff);
    pkt[6] = (uint8_t)(g_decoded_frames & 0xff);
    pkt[7] = (uint8_t)((g_decoded_frames >> 8) & 0xff);

    uint16_t *dst = (uint16_t *)(pkt + 8);
    for (int dy = 0; dy < out_h; dy++) {
        int sy = (dy * h) / out_h;
        for (int dx = 0; dx < out_w; dx++) {
            int sx = (dx * w) / out_w;
            int Y = y[sy * stride_y + sx];
            int U = u[(sy / 2) * stride_uv + (sx / 2)] - 128;
            int V = v[(sy / 2) * stride_uv + (sx / 2)] - 128;
            int R = clamp_u8(Y + ((359 * V) >> 8));
            int G = clamp_u8(Y - ((88 * U + 183 * V) >> 8));
            int B = clamp_u8(Y + ((454 * U) >> 8));
            dst[dy * out_w + dx] = (uint16_t)(((R & 0xF8) << 8) | ((G & 0xFC) << 3) | (B >> 3));
        }
    }

    sendto(g_vid_udp_fd, pkt, pix_bytes + 8, 0,
           (struct sockaddr *)&g_vid_udp_addr, sizeof(g_vid_udp_addr));
    free(pkt);
}

static void decode_h264_au(const uint8_t *au, size_t len) {
    if (!g_h264_ready || len == 0) return;
    u8 *pic = NULL;
    u32 w = 0, h = 0;
    u32 status = h264bsdDecode(&g_h264, (u8 *)au, (u32)len, &pic, &w, &h);
    if (status == H264BSD_PIC_RDY && pic && w > 0 && h > 0) {
        g_decoded_frames++;
        const uint8_t *y = pic;
        const uint8_t *u = pic + w * h;
        const uint8_t *v = u + (w * h) / 4;
        send_yuv420_udp(y, u, v, (int)w, (int)h, (int)w, (int)(w / 2));
    }
}

static void decode_vp8_au(const uint8_t *au, size_t len) {
    if (!g_vp8_ready || len == 0) return;
    if (vpx_codec_decode(&g_vp8, au, (unsigned int)len, NULL, 0) == VPX_CODEC_OK) {
        vpx_codec_iter_t iter = NULL;
        vpx_image_t *img;
        while ((img = vpx_codec_get_frame(&g_vp8, &iter)) != NULL) {
            if (img->fmt == VPX_IMG_FMT_I420) {
                g_decoded_frames++;
                send_yuv420_udp(img->planes[0], img->planes[1], img->planes[2],
                                (int)img->d_w, (int)img->d_h,
                                img->stride[0], img->stride[1]);
            }
        }
    }
}

int glass_video_init(void) {
    if (g_inited) return 0;

    if (h264bsdInit(&g_h264, 1) == 0) {
        g_h264_ready = true;
    } else {
        printf("[!] tinyh264 init failed\n");
    }

    vpx_codec_dec_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.threads = 1;
    if (vpx_codec_dec_init(&g_vp8, vpx_codec_vp8_dx(), &cfg, 0) == VPX_CODEC_OK) {
        g_vp8_ready = true;
    } else {
        printf("[!] libvpx_vp8 init failed\n");
    }

    g_inited = true;
    printf("[+] glass_video initialized (tinyh264=%d, libvpx_vp8=%d, UDP :%d)\n",
           g_h264_ready ? 1 : 0, g_vp8_ready ? 1 : 0, VIDEO_UDP_PORT);
    return 0;
}

void glass_video_close(void) {
    glass_video_stop();
    if (g_h264_ready) {
        h264bsdShutdown(&g_h264);
        g_h264_ready = false;
    }
    if (g_vp8_ready) {
        vpx_codec_destroy(&g_vp8);
        g_vp8_ready = false;
    }
    if (g_vid_udp_fd >= 0) {
        close(g_vid_udp_fd);
        g_vid_udp_fd = -1;
    }
    g_inited = false;
}

int glass_video_start(uint8_t codec) {
    if (!g_inited) glass_video_init();
    g_codec = (codec == GLASS_VIDEO_CODEC_VP8) ? GLASS_VIDEO_CODEC_VP8 : GLASS_VIDEO_CODEC_H264;
    g_rx_len = 0;
    g_rx_bytes = 0;
    g_decoded_frames = 0;
    g_active = true;
    printf("[+] glass_video started (codec=%s)\n",
           g_codec == GLASS_VIDEO_CODEC_VP8 ? "VP8 (libvpx_vp8)" : "H.264 (tinyh264)");
    return 0;
}

void glass_video_feed(const uint8_t *data, size_t len) {
    if (!g_active || !data || len == 0) return;
    g_rx_bytes += (uint32_t)len;

    if (g_rx_len + len > sizeof(g_rx_buf)) {
        g_rx_len = 0;
        return;
    }
    memcpy(g_rx_buf + g_rx_len, data, len);
    g_rx_len += len;

    size_t pos = 0;
    while (pos + VIDEO_HDR_SIZE <= g_rx_len) {
        if (g_rx_buf[pos] != VIDEO_HDR_MAGIC) {
            pos++;
            continue;
        }
        uint32_t au_len = (uint32_t)g_rx_buf[pos + 4] |
                          ((uint32_t)g_rx_buf[pos + 5] << 8) |
                          ((uint32_t)g_rx_buf[pos + 6] << 16) |
                          ((uint32_t)g_rx_buf[pos + 7] << 24);
        if (au_len == 0 || au_len > VIDEO_MAX_AU_SIZE) {
            pos++;
            continue;
        }
        if (pos + VIDEO_HDR_SIZE + au_len > g_rx_len) {
            break;
        }
        const uint8_t *au = g_rx_buf + pos + VIDEO_HDR_SIZE;
        if (g_codec == GLASS_VIDEO_CODEC_VP8) {
            decode_vp8_au(au, au_len);
        } else {
            decode_h264_au(au, au_len);
        }
        pos += VIDEO_HDR_SIZE + au_len;
    }

    if (pos > 0) {
        g_rx_len -= pos;
        if (g_rx_len > 0) {
            memmove(g_rx_buf, g_rx_buf + pos, g_rx_len);
        }
    }
}

void glass_video_stop(void) {
    if (g_active) {
        printf("[*] glass_video stopped (rx=%u B, decoded=%u frames)\n",
               g_rx_bytes, g_decoded_frames);
    }
    g_active = false;
    g_codec = GLASS_VIDEO_CODEC_NONE;
    g_rx_len = 0;
}

bool glass_video_is_active(void) {
    return g_active;
}

uint8_t glass_video_codec(void) {
    return g_codec;
}

uint32_t glass_video_decoded_frames(void) {
    return g_decoded_frames;
}

uint32_t glass_video_received_bytes(void) {
    return g_rx_bytes;
}
