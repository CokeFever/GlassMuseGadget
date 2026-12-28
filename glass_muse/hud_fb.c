/*
 * hud_fb.c: Minimal animated "Muse Charm" orb HUD rendered directly to
 * Google Glass /dev/graphics/fb0 (640x360, 32bpp).
 * Zero external dependencies, zero font files.
 */

#include "hud_fb.h"

#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define FB_PATH   "/dev/graphics/fb0"
#define FB_W      640
#define FB_H      360

static int g_fb_fd = -1;
static uint32_t *g_fb_mem = NULL;
static uint32_t g_fb_size = FB_W * FB_H * 4;
static uint32_t g_backbuf[FB_W * FB_H];
static uint32_t g_page = 0;
static struct fb_var_screeninfo g_vinfo;
static struct fb_fix_screeninfo g_finfo;
static int g_stride_px = FB_W;
static enum glass_hud_state g_state = HUD_STATE_ADVERTISING;
static uint8_t g_batt = 100;
static char g_subtitle[64] = "MuseGadget-2676BA";
static uint32_t g_last_draw_ms = 0;

/* Minimal 5x7 uppercase ASCII bitmap font (covers space, 0-9, A-Z, punctuation) */
static const uint8_t font5x7_glyph(char c, int row) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    static const struct { char ch; uint8_t r[7]; } g[] = {
        {' ', {0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
        {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
        {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
        {':', {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}},
        {'%', {0x18,0x19,0x02,0x04,0x08,0x13,0x03}},
        {'/', {0x01,0x02,0x02,0x04,0x08,0x08,0x10}},
        {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
        {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
        {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
        {'2', {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}},
        {'3', {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}},
        {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
        {'5', {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
        {'6', {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}},
        {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
        {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
        {'9', {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
        {'A', {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}},
        {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
        {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
        {'D', {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}},
        {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
        {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
        {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}},
        {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
        {'I', {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}},
        {'J', {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}},
        {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
        {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
        {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
        {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
        {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
        {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
        {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
        {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
        {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
        {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
        {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
        {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
        {'W', {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}},
        {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
        {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
        {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
    };
    for (size_t i = 0; i < sizeof(g) / sizeof(g[0]); i++) {
        if (g[i].ch == c) return g[i].r[row];
    }
    return 0;
}

static inline uint32_t pack_color(uint8_t r, uint8_t g, uint8_t b) {
    /* Glass OMAP4 fb0 is 32-bit BGRA/ARGB; alpha 0xFF */
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void draw_pixel(int x, int y, uint32_t col) {
    if (x < 0 || x >= FB_W || y < 0 || y >= FB_H) return;
    g_backbuf[y * FB_W + x] = col;
}

static void draw_rect(int x0, int y0, int w, int h, uint32_t col) {
    for (int y = y0; y < y0 + h; y++) {
        for (int x = x0; x < x0 + w; x++) {
            draw_pixel(x, y, col);
        }
    }
}

static void draw_text(int x, int y, const char *s, int scale, uint32_t col) {
    int cx = x;
    while (*s) {
        for (int r = 0; r < 7; r++) {
            uint8_t bits = font5x7_glyph(*s, r);
            for (int c = 0; c < 5; c++) {
                if (bits & (1u << (4 - c))) {
                    draw_rect(cx + c * scale, y + r * scale, scale, scale, col);
                }
            }
        }
        cx += 6 * scale;
        s++;
    }
}

static void draw_text_centered(int y, const char *s, int scale, uint32_t col) {
    int len = (int)strlen(s);
    int tw = len * 6 * scale - scale;
    draw_text((FB_W - tw) / 2, y, s, scale, col);
}

static void draw_orb(int cx, int cy, float base_r, float glow_r, uint8_t cr, uint8_t cg, uint8_t cb) {
    int rmax = (int)(glow_r + 2.0f);
    for (int y = cy - rmax; y <= cy + rmax; y++) {
        if (y < 0 || y >= FB_H) continue;
        float dy = (float)(y - cy);
        for (int x = cx - rmax; x <= cx + rmax; x++) {
            if (x < 0 || x >= FB_W) continue;
            float dx = (float)(x - cx);
            float d = sqrtf(dx * dx + dy * dy);
            if (d <= base_r) {
                /* Bright core highlight slightly top-left */
                float hl = 1.0f - (sqrtf((dx + base_r * 0.25f) * (dx + base_r * 0.25f) +
                                         (dy + base_r * 0.25f) * (dy + base_r * 0.25f)) / (base_r * 1.4f));
                if (hl < 0.0f) hl = 0.0f;
                uint8_t rr = (uint8_t)(cr + (255 - cr) * hl * 0.65f);
                uint8_t gg = (uint8_t)(cg + (255 - cg) * hl * 0.65f);
                uint8_t bb = (uint8_t)(cb + (255 - cb) * hl * 0.65f);
                g_backbuf[y * FB_W + x] = pack_color(rr, gg, bb);
            } else if (d <= glow_r) {
                float t = 1.0f - (d - base_r) / (glow_r - base_r);
                float a = t * t * 0.65f;
                uint8_t rr = (uint8_t)(cr * a);
                uint8_t gg = (uint8_t)(cg * a);
                uint8_t bb = (uint8_t)(cb * a);
                g_backbuf[y * FB_W + x] = pack_color(rr, gg, bb);
            }
        }
    }
}

int glass_hud_init(void) {
    g_fb_fd = open(FB_PATH, O_RDWR);
    if (g_fb_fd < 0) {
        perror("[-] hud open fb0");
        return -1;
    }
    if (ioctl(g_fb_fd, FBIOGET_FSCREENINFO, &g_finfo) == 0 &&
        ioctl(g_fb_fd, FBIOGET_VSCREENINFO, &g_vinfo) == 0) {
        g_stride_px = (g_finfo.line_length >= FB_W * 4) ? (int)(g_finfo.line_length / 4) : FB_W;
        g_fb_size = g_finfo.smem_len ? g_finfo.smem_len : (uint32_t)(g_stride_px * FB_H * 4);
        printf("[+] fb0 info: %ux%u bpp=%u line_length=%u smem_len=%u yoffset=%u\n",
               g_vinfo.xres, g_vinfo.yres, g_vinfo.bits_per_pixel,
               g_finfo.line_length, g_finfo.smem_len, g_vinfo.yoffset);
    }
    ioctl(g_fb_fd, FBIOBLANK, FB_BLANK_UNBLANK);
    g_vinfo.yoffset = 0;
    ioctl(g_fb_fd, FBIOPAN_DISPLAY, &g_vinfo);

    g_fb_mem = (uint32_t *)mmap(NULL, g_fb_size, PROT_READ | PROT_WRITE, MAP_SHARED, g_fb_fd, 0);
    if (g_fb_mem == MAP_FAILED) {
        perror("[-] hud mmap fb0");
        g_fb_mem = NULL;
        close(g_fb_fd);
        g_fb_fd = -1;
        return -1;
    }
    printf("[+] Glass HUD initialized (%dx%d on %s)\n", FB_W, FB_H, FB_PATH);
    return 0;
}

void glass_hud_close(void) {
    if (g_fb_mem) {
        memset(g_fb_mem, 0, g_fb_size);
        munmap(g_fb_mem, g_fb_size);
        g_fb_mem = NULL;
    }
    if (g_fb_fd >= 0) {
        close(g_fb_fd);
        g_fb_fd = -1;
    }
}

void glass_hud_set_state(enum glass_hud_state state, const char *subtitle) {
    g_state = state;
    if (subtitle) {
        strncpy(g_subtitle, subtitle, sizeof(g_subtitle) - 1);
        g_subtitle[sizeof(g_subtitle) - 1] = '\0';
    }
}

void glass_hud_set_battery(uint8_t pct) {
    g_batt = pct;
}

static void draw_pixel_avatar(int cx, int cy, float pulse, float phase, enum glass_hud_state st, uint8_t r, uint8_t g, uint8_t b) {
    /* Soft outer halo */
    draw_orb(cx, cy, 50.0f + pulse * 6.0f, 94.0f + pulse * 14.0f, r, g, b);

    /* Dark rounded inner visor/face so eyes pop crisply on the prism */
    uint32_t face_bg = pack_color(12, 16, 24);
    for (int y = -30; y <= 30; y++) {
        for (int x = -38; x <= 38; x++) {
            float fx = (float)x / 38.0f;
            float fy = (float)y / 30.0f;
            if (fx * fx + fy * fy <= 1.0f) {
                draw_pixel(cx + x, cy + y, face_bg);
            }
        }
    }

    uint32_t eye_col = pack_color(255, 255, 255);
    /* Blink every ~3.2s when idle */
    int blink = ((int)(phase * 100.0f) % 628) < 28 && (st == HUD_STATE_CONNECTED_IDLE || st == HUD_STATE_ADVERTISING);

    if (st == HUD_STATE_LISTENING) {
        /* Big attentive eyes + animated listening bars */
        draw_rect(cx - 22, cy - 16, 12, 20, eye_col);
        draw_rect(cx + 10, cy - 16, 12, 20, eye_col);
        for (int i = -2; i <= 2; i++) {
            float w = 0.5f + 0.5f * sinf(phase * 4.0f + (float)i * 1.1f);
            int bh = 4 + (int)(w * 12.0f);
            draw_rect(cx + i * 8 - 2, cy + 16 - bh / 2, 4, bh, pack_color(80, 255, 140));
        }
    } else if (st == HUD_STATE_THINKING) {
        /* Looking up/sideways + spinning thinking dots */
        int ox = (int)(sinf(phase * 2.0f) * 6.0f);
        draw_rect(cx - 20 + ox, cy - 12, 10, 10, eye_col);
        draw_rect(cx + 10 + ox, cy - 12, 10, 10, eye_col);
        for (int i = 0; i < 3; i++) {
            int dy = (int)(sinf(phase * 4.0f + (float)i * 1.2f) * 4.0f);
            draw_rect(cx - 12 + i * 10, cy + 12 + dy, 5, 5, pack_color(230, 160, 255));
        }
    } else if (st == HUD_STATE_RESPONDING) {
        /* Happy eyes + talking mouth */
        draw_rect(cx - 22, cy - 12, 12, 12, eye_col);
        draw_rect(cx + 10, cy - 12, 12, 12, eye_col);
        int mh = 4 + (int)(pulse * 12.0f);
        draw_rect(cx - 14, cy + 12 - mh / 2, 28, mh, pack_color(140, 235, 255));
    } else if (blink) {
        /* Cute closed-eye blink */
        draw_rect(cx - 22, cy - 6, 12, 4, eye_col);
        draw_rect(cx + 10, cy - 6, 12, 4, eye_col);
        draw_rect(cx - 8, cy + 12, 16, 3, eye_col);
    } else {
        /* Calm smiling Muse Charm avatar */
        draw_rect(cx - 22, cy - 14, 12, 16, eye_col);
        draw_rect(cx + 10, cy - 14, 12, 16, eye_col);
        /* Tiny smile */
        draw_rect(cx - 10, cy + 12, 20, 3, eye_col);
        draw_rect(cx - 13, cy + 9, 3, 3, eye_col);
        draw_rect(cx + 10, cy + 9, 3, 3, eye_col);
    }
}

void glass_hud_render_tick(uint32_t now_ms) {
    if (!g_fb_mem) return;
    if (now_ms - g_last_draw_ms < 50) return; /* ~20 FPS */
    g_last_draw_ms = now_ms;

    /* Clear off-screen backbuffer (zero flicker!) */
    memset(g_backbuf, 0, sizeof(g_backbuf));

    float phase = (float)(now_ms % 2400u) / 2400.0f * 6.2831853f;
    float pulse = 0.5f + 0.5f * sinf(phase);

    uint8_t r = 0, g = 180, b = 255;
    const char *title = "MUSE CHARM";
    float orb_r = 46.0f + pulse * 8.0f;
    float glow_r = 86.0f + pulse * 18.0f;

    switch (g_state) {
        case HUD_STATE_ADVERTISING:
            r = 255; g = 160; b = 30;
            title = "READY TO PAIR";
            break;
        case HUD_STATE_CONFIRM:
            r = 60; g = 140; b = 255;
            title = "PRESS CAMERA KEY";
            orb_r = 52.0f + pulse * 14.0f;
            glow_r = 96.0f + pulse * 26.0f;
            break;
        case HUD_STATE_CONNECTED_IDLE:
            r = 20; g = 130; b = 255; /* Pure unmistakable royal blue */
            title = "MUSE CONNECTED";
            orb_r = 42.0f + pulse * 6.0f;
            break;
        case HUD_STATE_LISTENING:
            r = 40; g = 255; b = 80;
            title = "LISTENING...";
            orb_r = 54.0f + pulse * 16.0f;
            glow_r = 104.0f + pulse * 26.0f;
            break;
        case HUD_STATE_THINKING:
            r = 200; g = 70; b = 255;
            title = "THINKING...";
            orb_r = 44.0f + 10.0f * sinf(phase * 2.0f);
            break;
        case HUD_STATE_RESPONDING:
            r = 60; g = 220; b = 255;
            title = "RESPONDING";
            break;
        case HUD_STATE_DONE:
            r = 50; g = 255; b = 160;
            title = "DONE";
            break;
        case HUD_STATE_ERROR:
            r = 255; g = 60; b = 60;
            title = "ERROR";
            break;
    }

    (void)orb_r;
    (void)glow_r;
    /* Draw animated Muse Charm avatar face */
    draw_pixel_avatar(FB_W / 2, 145, pulse, phase, g_state, r, g, b);

    /* Title & subtitle */
    draw_text_centered(252, title, 3, pack_color(255, 255, 255));
    draw_text_centered(292, g_subtitle, 2, pack_color(170, 190, 200));

    /* Top-right battery indicator */
    char batt_str[16];
    snprintf(batt_str, sizeof(batt_str), "%u%%", g_batt);
    draw_text(FB_W - 86, 18, batt_str, 2, pack_color(180, 255, 200));
    /* Top-left brand label */
    draw_text(20, 18, "GLASS X MUSE", 2, pack_color(120, 140, 160));

    /* Copy complete off-screen frame atomically to front buffer (zero clear flicker, no VBL stall) */
    uint32_t *dst = g_fb_mem;
    if (g_stride_px == FB_W) {
        memcpy(dst, g_backbuf, sizeof(g_backbuf));
    } else {
        for (int y = 0; y < FB_H; y++) {
            memcpy(dst + y * g_stride_px, g_backbuf + y * FB_W, FB_W * 4);
        }
    }
    g_vinfo.yoffset = 0;
    g_vinfo.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
    (void)ioctl(g_fb_fd, FBIOPAN_DISPLAY, &g_vinfo);
}
