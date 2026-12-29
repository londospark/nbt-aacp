/* Host test of nbt_sli.h: CarPlay Waze speed limit sign detection, condensed/wide digits,
 * split800 square-pixel aspect, single-digit 5, 90 vs 10, 130 vs 110/35/30, and sli_track confirmation; Android Auto's
 * lower half of the picture and its rules (sli_track_aa).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu
 *
 *   gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -Isrc/android_auto/decoder \
 *       src/android_auto/decoder/test_sli_host.c -lm -o test_sli && ./test_sli
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define say(...) ((void)0)
#include "nbt_sli.h"

static int g_bad, g_n;
static void check(const char* what, int ok)
{
    ++g_n;
    if (!ok) {
        ++g_bad;
        printf("FAIL %s\n", what);
    }
}

struct yuv_frame {
    int w, h;
    uint8_t* y;
    uint8_t* u;
    uint8_t* v;
};

static struct yuv_frame frame_alloc(int w, int h)
{
    struct yuv_frame f;
    f.w = w;
    f.h = h;
    f.y = (uint8_t*)calloc((size_t)w * (size_t)h, 1);
    f.u = (uint8_t*)calloc((size_t)(w / 2) * (size_t)(h / 2), 1);
    f.v = (uint8_t*)calloc((size_t)(w / 2) * (size_t)(h / 2), 1);
    return f;
}

static void frame_free(struct yuv_frame* f)
{
    free(f->y);
    free(f->u);
    free(f->v);
    f->y = f->u = f->v = 0;
}

static void rgb_to_yuv420(const uint8_t* rgb, struct yuv_frame* f)
{
    const int w = f->w, h = f->h, cw = w / 2, ch = h / 2;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            int yv = 16 + (66 * p[0] + 129 * p[1] + 25 * p[2] + 128) / 256;
            if (yv < 0) yv = 0;
            if (yv > 255) yv = 255;
            f->y[(size_t)y * (size_t)w + (size_t)x] = (uint8_t)yv;
        }
    }
    for (int cy = 0; cy < ch; ++cy) {
        for (int cx = 0; cx < cw; ++cx) {
            int rs = 0, gs = 0, bs = 0;
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    const uint8_t* p = rgb + ((size_t)(cy * 2 + dy) * (size_t)w + (size_t)(cx * 2 + dx)) * 3;
                    rs += p[0];
                    gs += p[1];
                    bs += p[2];
                }
            }
            const int r = rs / 4, g = gs / 4, b = bs / 4;
            int uv = 128 + (-38 * r - 74 * g + 112 * b + 128) / 256;
            int vv = 128 + (112 * r - 94 * g - 18 * b + 128) / 256;
            if (uv < 0) uv = 0; else if (uv > 255) uv = 255;
            if (vv < 0) vv = 0; else if (vv > 255) vv = 255;
            f->u[(size_t)cy * (size_t)cw + (size_t)cx] = (uint8_t)uv;
            f->v[(size_t)cy * (size_t)cw + (size_t)cx] = (uint8_t)vv;
        }
    }
}

/* Draw a digit from sn_digit[font * 10 + d] bilinearly scaled into (x0, y0, dw, dh) */
static void draw_glyph(uint8_t* rgb, int w, int h, int font, int d, int x0, int y0, int dw, int dh)
{
    const signed char* tpl = sn_digit[font * 10 + d];
    int vmin = 127, vmax = -128;
    for (int i = 0; i < 96; ++i) {
        if (tpl[i] < vmin) vmin = tpl[i];
        if (tpl[i] > vmax) vmax = tpl[i];
    }
    const float inv = 1.0f / (float)(vmax > vmin ? vmax - vmin : 1);
    for (int py = 0; py < dh; ++py) {
        const float ty = ((float)py + 0.5f) * 12.0f / (float)dh - 0.5f;
        int r0 = (int)floorf(ty), r1 = r0 + 1;
        const float fy = ty - (float)r0;
        if (r0 < 0) r0 = 0;
        if (r1 > 11) r1 = 11;
        if (r0 > 11) r0 = 11;
        if (r1 < 0) r1 = 0;
        for (int px = 0; px < dw; ++px) {
            const float tx = ((float)px + 0.5f) * 8.0f / (float)dw - 0.5f;
            int c0 = (int)floorf(tx), c1 = c0 + 1;
            const float fx = tx - (float)c0;
            if (c0 < 0) c0 = 0;
            if (c1 > 7) c1 = 7;
            if (c0 > 7) c0 = 7;
            if (c1 < 0) c1 = 0;
            const float v00 = (float)(tpl[r0 * 8 + c0] - vmin) * inv;
            const float v10 = (float)(tpl[r0 * 8 + c1] - vmin) * inv;
            const float v01 = (float)(tpl[r1 * 8 + c0] - vmin) * inv;
            const float v11 = (float)(tpl[r1 * 8 + c1] - vmin) * inv;
            const float ink = (v00 * (1.0f - fx) + v10 * fx) * (1.0f - fy) +
                              (v01 * (1.0f - fx) + v11 * fx) * fy;
            const int gx = x0 + px, gy = y0 + py;
            if (gx >= 0 && gx < w && gy >= 0 && gy < h) {
                uint8_t* p = rgb + ((size_t)gy * (size_t)w + (size_t)gx) * 3;
                const int val = (int)(250.0f * (1.0f - ink) + 18.0f * ink + 0.5f);
                p[0] = p[1] = p[2] = (uint8_t)(val < 0 ? 0 : val > 255 ? 255 : val);
            }
        }
    }
}

/* Render a synthetic European speed limit sign onto an RGB buffer */
static void draw_sign(uint8_t* rgb, int w, int h, int cx, int cy, int rx, int ry, int ring_w, int outer_white,
                      const uint8_t bg[3], const uint8_t ring_rgb[3], int font, const char* text,
                      int dw, int dh, int gap)
{
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            p[0] = bg[0]; p[1] = bg[1]; p[2] = bg[2];
        }
    const int r_out_x = rx + outer_white, r_out_y = ry + outer_white;
    const int r_in_x = rx - ring_w, r_in_y = ry - ring_w;
    for (int y = cy - r_out_y - 1; y <= cy + r_out_y + 1; ++y) {
        if (y < 0 || y >= h) continue;
        for (int x = cx - r_out_x - 1; x <= cx + r_out_x + 1; ++x) {
            if (x < 0 || x >= w) continue;
            const float dx = (float)(x - cx), dy = (float)(y - cy);
            const float e_out = (dx * dx) / (float)(r_out_x * r_out_x) + (dy * dy) / (float)(r_out_y * r_out_y);
            const float e_ring = (dx * dx) / (float)(rx * rx) + (dy * dy) / (float)(ry * ry);
            const float e_in = (dx * dx) / (float)(r_in_x * r_in_x) + (dy * dy) / (float)(r_in_y * r_in_y);
            uint8_t* p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            if (e_in <= 1.0f) {
                p[0] = 250; p[1] = 250; p[2] = 250;
            } else if (e_ring <= 1.0f) {
                p[0] = ring_rgb[0]; p[1] = ring_rgb[1]; p[2] = ring_rgb[2];
            } else if (outer_white > 0 && e_out <= 1.0f) {
                p[0] = 250; p[1] = 250; p[2] = 250;
            }
        }
    }
    const int n = (int)strlen(text);
    const int total_w = n * dw + (n - 1) * gap;
    int x = cx - total_w / 2;
    const int y = cy - dh / 2;
    for (int i = 0; i < n; ++i) {
        draw_glyph(rgb, w, h, font, text[i] - '0', x, y, dw, dh);
        x += dw + gap;
    }
}

static int run_sign(int w, int h, int cx, int cy, int rx, int ry, int ring_w, int outer_white,
                    const uint8_t bg[3], const uint8_t ring_rgb[3], int font, const char* text,
                    int dw, int dh, int gap, int x_aspect_q8)
{
    uint8_t* rgb = (uint8_t*)malloc((size_t)w * (size_t)h * 3);
    struct yuv_frame f = frame_alloc(w, h);
    draw_sign(rgb, w, h, cx, cy, rx, ry, ring_w, outer_white, bg, ring_rgb, font, text, dw, dh, gap);
    rgb_to_yuv420(rgb, &f);
    int alert = 0;
    const int sp = sli_analyze_yuv_aspect(f.y, f.w, f.u, f.v, f.w / 2, f.w, f.h, x_aspect_q8, &alert);
    frame_free(&f);
    free(rgb);
    return sp;
}

static void test_waze_condensed(void)
{
    /* Matches the real CarPlay Waze night-mode screenshot: 1280x480, salmon-pink ring, r=21, rim=5,
     * condensed digits ~7x17 px (vis_aspect_q8 = 105, which previously triggered the '1' short-circuit!) */
    static const uint8_t kNightBg[3] = { 26, 35, 50 };
    static const uint8_t kWazePink[3] = { 247, 113, 112 };
    static const uint8_t kDayBg[3] = { 238, 238, 232 };
    static const uint8_t kRed[3] = { 225, 30, 35 };

    check("condensed night 5 (single digit)",
          run_sign(1280, 480, 1183, 55, 21, 21, 5, 0, kNightBg, kWazePink, 0, "5", 7, 17, 2, 256) == 5);
    check("condensed night 90 (must not become 10)",
          run_sign(1280, 480, 1183, 55, 21, 21, 5, 0, kNightBg, kWazePink, 0, "90", 7, 17, 2, 256) == 90);
    check("condensed night 130 (must not become 110/35/30)",
          run_sign(1280, 480, 1183, 55, 21, 21, 5, 0, kNightBg, kWazePink, 0, "130", 6, 15, 2, 256) == 130);

    static const int kSpeeds[] = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140 };
    for (size_t i = 0; i < sizeof(kSpeeds) / sizeof(kSpeeds[0]); ++i) {
        char txt[8], label[64];
        snprintf(txt, sizeof(txt), "%d", kSpeeds[i]);
        const int n = (int)strlen(txt);
        const int dw = n == 3 ? 6 : 7;
        const int dh = n == 3 ? 15 : 17;
        snprintf(label, sizeof(label), "condensed Waze %d (night)", kSpeeds[i]);
        check(label, run_sign(1280, 480, 1183, 55, 21, 21, 5, 0, kNightBg, kWazePink, 2, txt, dw, dh, 2, 256) == kSpeeds[i]);
        snprintf(label, sizeof(label), "condensed Waze %d (day + outer white halo)", kSpeeds[i]);
        check(label, run_sign(1280, 480, 1183, 55, 22, 22, 5, 2, kDayBg, kRed, 4, txt, dw, dh, 2, 256) == kSpeeds[i]);
    }
}

static void test_wide_and_halo_and_split800(void)
{
    static const uint8_t kNightBg[3] = { 30, 38, 52 };
    static const uint8_t kDayBg[3] = { 238, 238, 232 };
    static const uint8_t kRed[3] = { 225, 30, 35 };

    /* Wide font (Verdana Bold = font 3, bw/bh = 0.80 -> previously split '9' into '10' / '110' / '140') */
    check("wide Verdana 90 (must not split)",
          run_sign(1280, 480, 1100, 80, 28, 28, 4, 0, kDayBg, kRed, 3, "90", 15, 19, 3, 256) == 90);
    check("wide Verdana 80 (must not split)",
          run_sign(1280, 480, 1100, 80, 28, 28, 4, 0, kDayBg, kRed, 3, "80", 15, 19, 3, 256) == 80);

    /* Night map + 2px outer white border (previously wl/wr marked red ring as ink -> nbox=4/5) */
    check("night + outer white border 90",
          run_sign(1280, 480, 1150, 70, 22, 22, 4, 2, kNightBg, kRed, 0, "90", 9, 17, 2, 256) == 90);
    check("night + outer white border 130",
          run_sign(1280, 480, 1150, 70, 24, 24, 4, 2, kNightBg, kRed, 0, "130", 7, 16, 2, 256) == 130);

    /* CarPlay split800: 800x480 with 1:1 square pixels (x_aspect_q8 = 256) */
    check("CarPlay split800 (800x480 square) 90",
          run_sign(800, 480, 720, 60, 21, 21, 5, 0, kNightBg, kRed, 0, "90", 7, 17, 2, 256) == 90);
    check("CarPlay split800 (800x480 square) 130",
          run_sign(800, 480, 720, 60, 21, 21, 5, 0, kNightBg, kRed, 0, "130", 6, 15, 2, 256) == 130);

    /* Anamorphic 800x480 Android Auto (1.6x wide pixels, x_aspect_q8 = 410): rx = ry / 1.6 */
    check("Anamorphic 800x480 (x_aspect_q8=410) 90",
          run_sign(800, 480, 700, 70, 16, 26, 4, 0, kDayBg, kRed, 0, "90", 7, 19, 2, 410) == 90);
}

static void test_negatives(void)
{
    static const uint8_t kNightBg[3] = { 26, 35, 50 };
    static const uint8_t kRed[3] = { 225, 30, 35 };

    /* Single non-'5' digit (e.g. '9' alone) must NOT false-trigger 5 */
    check("single digit 9 rejected (not 5)",
          run_sign(640, 320, 320, 80, 21, 21, 5, 0, kNightBg, kRed, 0, "9", 8, 17, 2, 256) == 0);
    check("single digit 8 rejected (not 5)",
          run_sign(640, 320, 320, 80, 21, 21, 5, 0, kNightBg, kRed, 0, "8", 8, 17, 2, 256) == 0);

    /* Solid red circle (like YouTube Music dock icon) must return 0 */
    uint8_t* rgb = (uint8_t*)malloc(640 * 320 * 3);
    struct yuv_frame f = frame_alloc(640, 320);
    for (int y = 0; y < 320; ++y)
        for (int x = 0; x < 640; ++x) {
            uint8_t* p = rgb + ((size_t)y * 640 + (size_t)x) * 3;
            const int dx = x - 80, dy = y - 160;
            if (dx * dx + dy * dy <= 22 * 22) { p[0] = 235; p[1] = 20; p[2] = 30; }
            else { p[0] = 30; p[1] = 35; p[2] = 45; }
        }
    rgb_to_yuv420(rgb, &f);
    int alert = 0;
    check("solid red circle rejected", sli_analyze_yuv(f.y, f.w, f.u, f.v, f.w / 2, f.w, f.h, &alert) == 0);
    frame_free(&f);
    free(rgb);
}

static void test_sli_track(void)
{
    memset(&g_sli, 0, sizeof(g_sli));
    /* Single transient glitch from empty state must NOT latch */
    sli_track(10, 0, 1000);
    check("track: first read does not latch", g_sli.limit == 0 && g_sli.cand == 10 && g_sli.hits == 1);
    /* Replaced by two agreeing 90s */
    sli_track(90, 0, 1250);
    check("track: new cand resets hits to 1", g_sli.limit == 0 && g_sli.cand == 90 && g_sli.hits == 1);
    sli_track(90, 0, 1500);
    check("track: second agreeing read latches 90", g_sli.limit == 90 && g_sli.hits == 2);
    /* Single glitch while showing 90 does not overwrite */
    sli_track(10, 0, 2000);
    check("track: single glitch ignored", g_sli.limit == 90 && g_sli.cand == 10 && g_sli.hits == 1);
    /* Two agreeing 130s switch limit */
    sli_track(130, 0, 3000);
    check("track: first 130 pending", g_sli.limit == 90 && g_sli.cand == 130 && g_sli.hits == 1);
    sli_track(130, 0, 3250);
    check("track: second 130 switches limit", g_sli.limit == 130 && g_sli.hits == 2);
    /* Holds for 9 s, clears after > 9 s without reading */
    sli_track(0, 0, 12000);
    check("track: holds within 9 s", g_sli.limit == 130);
    sli_track(0, 0, 12251);
    check("track: clears after 9 s", g_sli.limit == 0);
    /* One read with none shown and then nothing: no longer waited for (the reader looks every 150 ms until then) */
    sli_track(50, 0, 13000);
    sli_track(0, 0, 21900);
    check("track: waits 9 s for the second read", g_sli.limit == 0 && g_sli.hits == 1);
    sli_track(0, 0, 22001);
    check("track: a single read is forgotten after 9 s", g_sli.limit == 0 && g_sli.hits == 0);
}

/* the alert with Waze's pulse (owner 2026-12-19): on with a read of the pulse, held 4 s after the last one */
static void test_pulse_alert(void)
{
    memset(&g_sli, 0, sizeof(g_sli));
    sli_pulse_read = 1;
    sli_track(50, 0, 20000);
    check("pulse alert: on with the pulse", g_sli.alert == 1);
    sli_pulse_read = 0;
    sli_track(50, 0, 23900);
    check("pulse alert: held 4 s", g_sli.alert == 1);
    sli_track(50, 0, 24100);
    check("pulse alert: off after 4 s", g_sli.alert == 0);
    sli_track(50, 1, 24600);
    check("pulse alert: Waze's own alert still shown", g_sli.alert == 1);
    memset(&g_sli, 0, sizeof(g_sli));
}

/* Waze's report card (sli_detect_card): its "Still there" button's vivid blue on the night map, as the owner's
 * screenshot (1280 x 480: the button at x 124..517, y 290..369); the route's cyan in the same place is no card */
static void test_report_card(void)
{
    const int w = 1280, h = 480;
    uint8_t* b = (uint8_t*)malloc((size_t)w * h * 3 / 2);
    for (int pass = 0; pass < 3; ++pass) {
        uint8_t *y = b, *u = b + w * h, *v = u + w * h / 4;
        memset(y, 45, (size_t)w * h);   /* the night map: Y 45, U 135, V 122 */
        memset(u, 135, (size_t)w * h / 4);
        memset(v, 122, (size_t)w * h / 4);
        const int by = pass == 2 ? 30 : 80;   /* pass 2: the button's blue, but only 15 rows high */
        for (int yy = 290; yy < 290 + (pass == 2 ? 15 : by); ++yy)
            for (int xx = 124; xx < 518; ++xx) {
                y[yy * w + xx] = pass == 1 ? 103 : 109;
                u[(yy >> 1) * (w / 2) + (xx >> 1)] = pass == 1 ? 157 : 200;
                v[(yy >> 1) * (w / 2) + (xx >> 1)] = pass == 1 ? 73 : 60;
            }
        const int card = sli_detect_card(y, w, u, v, w / 2, w, h);
        check(pass == 0 ? "report card: its blue button found" : pass == 1 ? "report card: the route's cyan is none"
                                                                          : "report card: a thin blue band is none",
              pass == 0 ? card == 1 : card == 0);
    }
    free(b);
}

/* Waze's speeding pulse (sli_read_pulse): a filled red disc with the new limit in white, no ring, about 2 s after the
 * limit drops under the speed. Drawn here as Waze's: the digits white where the glyph's ink is, red elsewhere. */
static int run_pulse(int cx, int cy, int r, const char* text, int dw, int dh, int gap, int fade)
{
    const int w = 1280, h = 480;
    static const uint8_t kRed[3] = { 225, 30, 35 }, kBg[3] = { 26, 35, 50 };
    uint8_t* rgb = (uint8_t*)malloc((size_t)w * (size_t)h * 3);
    uint8_t* ink = (uint8_t*)malloc((size_t)w * (size_t)h * 3);
    struct yuv_frame f = frame_alloc(w, h);
    for (int i = 0; i < w * h; ++i) {
        rgb[i * 3] = kBg[0]; rgb[i * 3 + 1] = kBg[1]; rgb[i * 3 + 2] = kBg[2];
        ink[i * 3] = ink[i * 3 + 1] = ink[i * 3 + 2] = 250;
    }
    const int n = (int)strlen(text), total_w = n * dw + (n - 1) * gap;
    for (int i = 0, x = cx - total_w / 2; i < n; ++i, x += dw + gap)
        draw_glyph(ink, w, h, 0, text[i] - '0', x, cy - dh / 2, dw, dh);
    for (int y = cy - r; y <= cy + r; ++y)
        for (int x = cx - r; x <= cx + r; ++x) {
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) > r * r)
                continue;
            uint8_t* p = rgb + ((size_t)y * w + x) * 3;
            const int digit = ink[((size_t)y * w + x) * 3] < 128;   /* the glyph's dark ink: Waze's white digit */
            for (int c = 0; c < 3; ++c) {
                const int v = digit ? 250 : kRed[c];
                p[c] = (uint8_t)(fade ? (v + kBg[c]) / 2 : v);   /* fade: half see-through over the dark map */
            }
        }
    rgb_to_yuv420(rgb, &f);
    int alert = 0;
    const int sp = sli_analyze_yuv_aspect(f.y, f.w, f.u, f.v, f.w / 2, f.w, f.h, 256, &alert);
    frame_free(&f);
    free(ink);
    free(rgb);
    return sp;
}

static void test_pulse(void)
{
    static const int kSpeeds[] = { 30, 50, 60, 70, 80, 90, 100, 130 };
    for (size_t i = 0; i < sizeof(kSpeeds) / sizeof(kSpeeds[0]); ++i) {
        char txt[8], label[64];
        snprintf(txt, sizeof(txt), "%d", kSpeeds[i]);
        const int three = kSpeeds[i] >= 100;
        snprintf(label, sizeof(label), "pulse %d, big", kSpeeds[i]);
        check(label, run_pulse(1100, 200, 60, txt, three ? 22 : 26, 50, 4, 0) == kSpeeds[i]);
        snprintf(label, sizeof(label), "pulse %d, small", kSpeeds[i]);
        check(label, run_pulse(1180, 90, 24, txt, three ? 9 : 11, 22, 2, 0) == kSpeeds[i]);
        snprintf(label, sizeof(label), "pulse %d, dimmed (half see-through)", kSpeeds[i]);
        check(label, run_pulse(1100, 200, 60, txt, three ? 22 : 26, 50, 4, 1) == kSpeeds[i]);
    }
    check("pulse: a red disc without digits not read", run_pulse(1100, 200, 60, "", 0, 0, 0, 0) == 0);
    /* only the top half, all its width (sli_x0_pct, sli_y1_pct): red with white digits low on the map is no limit
     * (car log 2026-12-19: 90 read as 50 and 5 just after recalculations); the home screen has its sign elsewhere */
    check("pulse: a disc low on the left not read", run_pulse(300, 380, 40, "50", 17, 34, 3, 0) == 0);
    check("pulse: a disc low on the right not read", run_pulse(1100, 380, 40, "50", 17, 34, 3, 0) == 0);
    check("pulse: a disc top left read (the home screen)", run_pulse(300, 90, 40, "50", 17, 34, 3, 0) == 50);
    check("pulse: a disc top right read (the map)", run_pulse(1100, 90, 40, "50", 17, 34, 3, 0) == 50);
}

/* Android Auto: the sign in the lower half (Google Maps and Waze have it there beside the speed), no pulse, no alert;
 * the next limit on Waze's "Reduced speed" card at the top is not the limit; the one at the shown sign's place before another */
static void test_android_picture(void)
{
    static const uint8_t kNight[3] = { 36, 47, 62 }, kDay[3] = { 238, 238, 232 }, kRed[3] = { 217, 48, 37 };
    static const int kSpeeds[] = { 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130 };
    char txt[8], label[80];
    check("android: CarPlay's search leaves the lower half alone",
          run_sign(1280, 480, 180, 420, 22, 22, 4, 2, kDay, kRed, 0, "30", 9, 17, 2, 256) == 0);
    sli_reset(1);
    for (size_t i = 0; i < sizeof(kSpeeds) / sizeof(kSpeeds[0]); ++i) {
        snprintf(txt, sizeof(txt), "%d", kSpeeds[i]);
        const int three = kSpeeds[i] >= 100;
        snprintf(label, sizeof(label), "android: %d low on the left, day", kSpeeds[i]);
        check(label, run_sign(1280, 480, 180, 420, 24, 24, 4, 2, kDay, kRed, 0, txt, three ? 8 : 11, 19, 2, 256) == kSpeeds[i]);
        check("android: ... and its place", sli_near(g_sli_aa.x, g_sli_aa.y, 180, 420));
        snprintf(label, sizeof(label), "android: %d low on the right, night", kSpeeds[i]);
        check(label, run_sign(1280, 480, 1200, 430, 24, 24, 4, 2, kNight, kRed, 0, txt, three ? 8 : 11, 19, 2, 256) == kSpeeds[i]);
    }
    /* Google Maps' thin ring, however it lies on the pixels; the digits' boxes grow with the sign */
    int read = 0, tried = 0;
    for (int r = 16; r <= 30; ++r)
        for (int at = 0; at < 4; ++at, ++tried)
            read += run_sign(640, 480, 180 + (at & 1), 420 + (at >> 1), r, r, 2, 2, kDay, kRed, 0, "40", r * 9 / 20, r * 4 / 5, 2, 256) == 40;
    check("android: a ring 2 px thin", read == tried);
    if (read != tried) printf("     %d of %d\n", read, tried);
    check("android: at the picture's edge", run_sign(1280, 480, 1255, 448, 22, 22, 4, 2, kDay, kRed, 0, "40", 10, 18, 2, 256) == 40);
    check("android: stretched 800 x 480, low on the left",
          run_sign(800, 480, 120, 420, 16, 26, 4, 0, kDay, kRed, 0, "60", 7, 19, 2, 410) == 60);
    check("android: not the next limit on a card at the top (Waze)",
          run_sign(1280, 480, 461, 48, 24, 24, 4, 2, kNight, kRed, 0, "40", 11, 19, 2, 256) == 0);
    check("android: no pulse", run_pulse(1100, 90, 40, "50", 17, 34, 3, 0) == 0);

    /* two signs, the better drawn one on the map: read alone it wins, but not over the shown sign's place */
    const int w = 1280, h = 480;
    uint8_t* a = (uint8_t*)malloc((size_t)w * h * 3), *b = (uint8_t*)malloc((size_t)w * h * 3);
    struct yuv_frame f = frame_alloc(w, h);
    draw_sign(a, w, h, 180, 420, 24, 24, 4, 2, kDay, kRed, 0, "30", 11, 19, 2);
    draw_sign(b, w, h, 700, 300, 30, 30, 5, 2, kDay, kRed, 0, "70", 14, 24, 3);
    for (int y = 260; y < 340; ++y)
        memcpy(a + ((size_t)y * w + 660) * 3, b + ((size_t)y * w + 660) * 3, 80 * 3);
    rgb_to_yuv420(a, &f);
    int alert = 1;
    g_sli_aa.ax = 180;
    g_sli_aa.ay = 420;
    check("android: the shown sign's place first",
          sli_analyze_yuv_aspect(f.y, w, f.u, f.v, w / 2, w, h, 256, &alert) == 30 && alert == 0);
    /* a small one on the map beside the app's, none shown yet (Waze, phone 2026-12-27) */
    sli_reset(1);
    draw_sign(b, w, h, 700, 300, 14, 14, 3, 1, kDay, kRed, 0, "40", 6, 11, 2);
    draw_sign(a, w, h, 180, 420, 24, 24, 4, 2, kDay, kRed, 0, "30", 11, 19, 2);
    uint8_t* c = (uint8_t*)malloc((size_t)w * h * 3);
    memcpy(c, a, (size_t)w * h * 3);
    for (int y = 260; y < 340; ++y)
        memcpy(c + ((size_t)y * w + 660) * 3, b + ((size_t)y * w + 660) * 3, 80 * 3);
    rgb_to_yuv420(c, &f);
    check("android: the larger sign before one is shown", sli_analyze_yuv_aspect(f.y, w, f.u, f.v, w / 2, w, h, 256, &alert) == 30);
    free(c);
    draw_sign(b, w, h, 700, 300, 30, 30, 5, 2, kDay, kRed, 0, "70", 14, 24, 3);
    for (int y = 260; y < 340; ++y)
        memcpy(a + ((size_t)y * w + 660) * 3, b + ((size_t)y * w + 660) * 3, 80 * 3);
    rgb_to_yuv420(a, &f);
    g_sli_aa.ax = 700;
    g_sli_aa.ay = 300;
    check("android: ... wherever that is", sli_analyze_yuv_aspect(f.y, w, f.u, f.v, w / 2, w, h, 256, &alert) == 70);

    /* red traffic under the ring: read where the sign is shown, not taken for a new one */
    for (int y = 380; y < 460; ++y)
        for (int x = 170 + (y - 380) / 2; x < 192 + (y - 380) / 2; ++x) {
            const int dx = x - 180, dy = y - 420;
            if (dx * dx + dy * dy > 25 * 25)
                memcpy(a + ((size_t)y * w + x) * 3, kRed, 3);
        }
    for (int y = 260; y < 340; ++y)
        for (int x = 660; x < 740; ++x)
            memcpy(a + ((size_t)y * w + x) * 3, kDay, 3);
    rgb_to_yuv420(a, &f);
    sli_reset(1);
    check("android: red traffic touches the ring, no sign known",
          sli_analyze_yuv_aspect(f.y, w, f.u, f.v, w / 2, w, h, 256, &alert) == 0);
    static const int kGeo[6] = { 180, 420, 24, 24, 20, 20 };
    memcpy(g_sli_aa.ageo, kGeo, sizeof(kGeo));
    g_sli_aa.ax = 180;
    g_sli_aa.ay = 420;
    check("android: ... the shown one is still read",
          sli_analyze_yuv_aspect(f.y, w, f.u, f.v, w / 2, w, h, 256, &alert) == 30 && g_sli_aa.x == 180);

    /* the look at the brightness alone between two full reads */
    static const char* const kTo[] = { "20", "40", "50", "60", "80", "90" };
    sli_reset(1);
    draw_sign(b, w, h, 445, 441, 19, 19, 2, 2, kDay, kRed, 0, "30", 8, 15, 2);
    rgb_to_yuv420(b, &f);
    for (int i = 0; i < 4; ++i) {
        const int sp = sli_analyze_yuv_aspect(f.y, w, f.u, f.v, w / 2, w, h, 256, &alert);
        sli_track_aa(sp, 0, 1000 * i);
        sli_watch_full(f.y, w, h, sp, 1000 * i);
    }
    check("android look: rows down to the sign's digits", g_sli.limit == 30 && sli_watch_due(3600) > 441 && sli_watch_due(3600) < 460);
    sli_watch_look(f.y, w, h, 3600);
    check("android look: the same sign stays", !g_sli_watch.changed && g_sli.seen == 3600);
    check("android look: a full read every 15 s anyhow", sli_watch_due(17900) && !sli_watch_due(18000));
    sli_watch_look(f.y, w / 2, h, 3700);
    check("android look: another picture size is a change", g_sli_watch.changed && !sli_watch_due(3800));
    for (size_t i = 0; i < sizeof(kTo) / sizeof(kTo[0]); ++i) {
        g_sli_watch.changed = 0;
        draw_sign(b, w, h, 445, 441, 19, 19, 2, 2, kDay, kRed, 0, kTo[i], 8, 15, 2);
        rgb_to_yuv420(b, &f);
        sli_watch_look(f.y, w, h, 3800);
        check("android look: another number is seen", g_sli_watch.changed && g_sli.seen == 3600);
    }

    /* Google Maps' 70: ring pixels above the digits, inside the measured disc (the inner radius 2 px too large) */
    draw_sign(b, w, h, 445, 441, 19, 19, 2, 2, kDay, kRed, 0, "70", 10, 15, 2);
    static const uint8_t kDark[3] = { 60, 20, 20 };
    for (int x = 440; x < 450; ++x)
        memcpy(b + ((size_t)425 * w + x) * 3, kDark, 3);
    rgb_to_yuv420(b, &f);
    int conf = 0;
    sli_reset(1);
    check("android: dark ring pixels above the digits are not theirs",
          sli_read_circle(f.y, w, f.u, f.v, w / 2, w, h, 445, 441, 19, 19, 17, 18, 256, &conf) == 70);
    frame_free(&f);
    free(a);
    free(b);
    sli_reset(0);
}

static int aa(int speed, int x, int y, int still, long long now)
{
    g_sli_aa.x = x;
    g_sli_aa.y = y;
    sli_track_aa(speed, still, now);
    return g_sli.limit;
}

static void test_android_track(void)
{
    sli_reset(1);
    aa(30, 180, 420, 0, 0);
    aa(30, 180, 420, 0, 400);
    check("android track: three reads in a second show nothing", aa(30, 180, 420, 0, 900) == 0 && !sli_aa_pending());
    check("android track: standing for 3 s shows it", aa(30, 181, 421, 0, 1900) == 0 && aa(30, 181, 421, 0, 2800) == 30);
    check("android track: another at the same place, once", aa(40, 180, 420, 0, 3300) == 30 && sli_aa_pending());
    check("android track: ... twice", aa(40, 180, 420, 0, 3700) == 40);
    /* a camera's 70 going by on the map, the app's sign covered: never shown, at no speed of the map */
    int seen = 0;
    for (int i = 0; i < 12; ++i)
        seen |= aa(70, 700, 100 + 2 * i, 0, 4000 + 400 * i) == 70;
    check("android track: a limit that moves with the map is none", !seen);
    check("android track: the old one gone 6 s after its last read", g_sli.limit == 40 && aa(0, 0, 0, 0, 9800) == 0);
    /* no picture for minutes: the same one again and again */
    sli_reset(1);
    for (int i = 0; i < 10; ++i)
        seen |= aa(50, 180, 420, 1, 1000 + 2000 * i) != 0;
    check("android track: a still picture alone shows nothing", !seen);
    for (int i = 0; i < 4; ++i)
        aa(50, 180, 420, 0, 30000 + 1000 * i);
    int kept = 1;
    for (int i = 0; i < 60; ++i)
        kept &= aa(50, 180, 420, 1, 34000 + 3000 * i) == 50;
    check("android track: a still picture keeps the shown one", kept);
    /* reads too far apart, and one miss between */
    sli_reset(1);
    aa(60, 180, 420, 0, 1000);
    aa(60, 180, 420, 0, 4000);
    check("android track: reads 3 s apart do not add up", aa(60, 180, 420, 0, 7000) == 0);
    aa(0, 0, 0, 0, 8000);
    aa(60, 180, 420, 0, 9000);
    check("android track: one miss between is all right", aa(60, 180, 420, 0, 10000) == 60);
    /* the sign's place changes with the app's layout */
    int gone = 0;
    for (int i = 0; i < 4; ++i)
        gone |= aa(60, 900, 400, 0, 11000 + 1000 * i) != 60;
    check("android track: followed to its new place, never gone", !gone && g_sli.limit == 60 && g_sli_aa.ax == 900);
    check("android track: no route for a while, then not at once", aa(60, 900, 400, 0, 60000) == 0);
    check("android track: ... but back at its place after two reads", sli_aa_pending() && aa(60, 900, 400, 0, 60200) == 60);
    check("android track: elsewhere 3 s again", aa(0, 0, 0, 0, 70000) == 0 && aa(50, 300, 400, 0, 70200) == 0 &&
          !sli_aa_pending() && aa(50, 300, 400, 0, 70400) == 0);
    sli_reset(0);
}

int main(void)
{
    test_waze_condensed();
    test_wide_and_halo_and_split800();
    test_negatives();
    test_sli_track();
    test_pulse();
    test_pulse_alert();
    test_report_card();
    test_android_picture();
    test_android_track();
    test_waze_condensed();   /* CarPlay's again after Android Auto */
    test_pulse();
    printf("%d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
