// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      work.c
//      Purpose :   What the Amiga's chips will cost, near enough : the blitter's loops, and a line drawn.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "amiga.h"
#include "work.h"

typedef uint16_t __attribute__((may_alias)) WORD16;

/**
 * @brief      The three usual blits, of so many words : clear, copy with a shift, and a cookie cut (A, B, C to D).
 */
void KEEPINRAM(WRKBlit)(uint8_t *chip,int kind,int rows,int words) {
    WORD16 *a = (WORD16 *)(chip + 0x100000),*b = (WORD16 *)(chip + 0x120000),*c = (WORD16 *)(chip + 0x140000),*d = c;
    for (int y = 0;y < rows;y++) {
        uint32_t oldA = 0,oldB = 0;
        if (kind == 0) for (int x = 0;x < words;x++) *d++ = 0;
        if (kind == 1) for (int x = 0;x < words;x++) { oldA = (oldA << 16) | *a++;*d++ = oldA >> 3; }
        if (kind == 2) for (int x = 0;x < words;x++) {
            oldA = (oldA << 16) | *a++;oldB = (oldB << 16) | *b++;
            const uint32_t m = oldA >> 3;
            *d++ = (m & (oldB >> 3)) | (~m & *c++);
        }
        a += 4;b += 4;d += 4;c = d;
    }
}

static uint32_t spread[256][2];                                                     // A byte's bits, a byte each
static uint32_t colours[256];                                                       // $RRGGBB
static uint8_t pixels[1280 + 16];

void WRKInitialise(void) {
    for (int i = 0;i < 256;i++) {
        uint8_t *p = (uint8_t *)spread[i];
        for (int b = 0;b < 8;b++) p[b] = (i >> (7 - b)) & 1;
        colours[i] = i * 0x010305;
    }
}

/**
 * @brief      Copy what a line's bitplanes would fetch.
 */
void KEEPINRAM(WRKCopyLine)(const uint8_t *chip,uint8_t *to,int planes,int bytes) {
    for (int p = 0;p < planes;p++) memcpy(to + p * 160,chip + 0x180000 + p * 0x4000,bytes);
}

typedef uint32_t __attribute__((may_alias)) WORD32;

static inline __attribute__((always_inline)) void _Pixels(const uint8_t *from,const int planes,int bytes) {
    WORD32 *out = (WORD32 *)pixels;
    for (int x = 0;x < bytes;x++) {
        uint32_t l = 0,h = 0;
        const uint8_t *b = from + (x ^ 1);
        for (int p = 0;p < planes;p++,b += 160) { const uint32_t *s = spread[*b];l |= s[0] << p;h |= s[1] << p; }
        *out++ = l;*out++ = h;
    }
}

#define MIX(a,b)        ((((a) ^ (b)) >> 1 & 0x7F7F7F) + ((a) & (b)))
#define FOUR(a,b,c,d)   { to[0] = (a) | ((b) << 24);to[1] = ((b) >> 8) | ((c) << 16);to[2] = ((c) >> 16) | ((d) << 8);to += 3; }

/**
 * @brief      Draw one : bits to pixels, then colours, across 960 of the display.
 *
 * @param[in]  scale  3 : each is 3 across. 1 : 3 for each 2, the middle one mixed
 */
void KEEPINRAM(WRKDrawLine)(const uint8_t *from,uint8_t *row,int planes,int bytes,int scale,bool ham) {
    if (planes == 5) _Pixels(from,5,bytes); else if (planes == 8) _Pixels(from,8,bytes); else _Pixels(from,planes,bytes);
    WORD32 *to = (WORD32 *)(row + 160 * 3);
    const int count = bytes * 8;
    static uint32_t held[1280 + 4];
    if (ham) {
        uint32_t c = 0;
        for (int x = 0;x < count;x++) {
            const uint32_t v = pixels[x];
            if (v < 64) c = colours[v];
            else { const int at = (v < 128) ? 0 : (v < 192) ? 16 : 8;c = (c & ~(0xFCu << at)) | ((v & 63) << (at + 2)); }
            held[x] = c;
        }
    }
    for (int x = 0;x < count;x += 4) {
        const uint8_t *p = pixels + x;
        const uint32_t *h = held + x;
        const uint32_t a = ham ? h[0] : colours[p[0]],b = ham ? h[1] : colours[p[1]],c = ham ? h[2] : colours[p[2]],d = ham ? h[3] : colours[p[3]];
        if (scale == 3) { FOUR(a,a,a,b);FOUR(b,b,c,c);FOUR(c,d,d,d); }
        else if (x & 4) {
            const uint32_t m = MIX(a,b),n = MIX(c,d);
            to[-1] |= a << 16;to[0] = (a >> 16) | (m << 8);to++;FOUR(b,c,n,d);
        } else {
            const uint32_t m = MIX(a,b),n = MIX(c,d);
            FOUR(a,m,b,c);to[0] = n | (d << 24);to[1] = d >> 8;to += 2;
        }
    }
}

/**
 * @brief      Paula's four channels, for so many samples : fetched from chip RAM, with volume, mixed to left and right.
 */
void KEEPINRAM(WRKSound)(const uint8_t *chip,int16_t *out,int count) {
    static uint32_t position[4],periods[4] = { 0x4A00,0x6300,0x8100,0x2F00 };
    for (int n = 0;n < count;n++) {
        int side[2] = { 0,0 };
        for (int c = 0;c < 4;c++) {
            position[c] += periods[c];
            const uint32_t at = 0x190000 + c * 0x4000 + ((position[c] >> 16) & 0x3FFF);
            side[(c + 1) >> 1 & 1] += (int8_t)chip[at ^ 1] * (40 + c * 8);
        }
        *out++ = side[0];*out++ = side[1];
    }
}
