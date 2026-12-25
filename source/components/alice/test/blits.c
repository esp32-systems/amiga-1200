// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      blits.c
//      Purpose :   Random blits, by the quick loops and by a plain one from the manual.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The plain one has nothing from blitter.c in it : each bit of the logic function, shift and fill is done on its own.
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "alice_module.h"

ALICE alice;
CHIPSET bus;
static ALICE mine;
static uint8_t *before,*after;

int64_t BUSTime(void) { return 0; }                                                 // (What blitter.c calls)
int BUSBeam(void) { return 0; }
void BUSSchedule(BUSEVENT event,int64_t at) { }
void PAUSetRequest(int n) { }
void ALCCopperLine(void) { }
void BUSSetCosts(void) { }
int ALCTakenClocks(void) { return 0; }

static uint32_t seed = 1;
static uint32_t _Random(void) { seed ^= seed << 13;seed ^= seed >> 17;seed ^= seed << 5;return seed; }

static uint16_t _Get(uint32_t a) { return *(uint16_t *)(after + (a & 0x1FFFFE)); }
static void _Put(uint32_t a,uint16_t d) { *(uint16_t *)(after + (a & 0x1FFFFE)) = d; }

static void _Slow(int width,int height) {
    #define M mine.blit
    const int down = (M.con1 >> 1) & 1,shiftA = M.con0 >> 12,shiftB = M.con1 >> 12,step = down ? -2 : 2,sign = down ? -1 : 1;
    uint16_t oldA = 0,oldB = 0,waiting = 0;
    uint32_t waitingAt = 0;
    int isWaiting = 0,any = 0;
    for (int y = 0;y < height;y++) {
        int fill = (M.con1 >> 2) & 1;
        for (int x = 0;x < width;x++) {
            if (M.con0 & 0x800) { M.a = _Get(M.pointA);M.pointA += step; }
            if (M.con0 & 0x400) {
                const uint16_t b = _Get(M.pointB);
                M.pointB += step;
                M.bShifted = 0;
                for (int i = 0;i < 16;i++) {                                        // Bit i comes from shiftB along
                    const int from = down ? i - shiftB : i + shiftB;
                    const int bit = (from < 0) ? (oldB >> (from + 16)) & 1 : (from > 15) ? (oldB >> (from - 16)) & 1 : (b >> from) & 1;
                    M.bShifted |= bit << i;
                }
                M.b = oldB = b;
            }
            if (M.con0 & 0x200) { M.c = _Get(M.pointC);M.pointC += step; }
            if (isWaiting) _Put(waitingAt,waiting);
            uint16_t a = M.a,d = 0;
            if (x == 0) a &= M.firstMask;
            if (x == width - 1) a &= M.lastMask;
            for (int i = 0;i < 16;i++) {
                const int from = down ? i - shiftA : i + shiftA;
                const int bitA = (from < 0) ? (oldA >> (from + 16)) & 1 : (from > 15) ? (oldA >> (from - 16)) & 1 : (a >> from) & 1;
                int bit = (M.con0 >> (bitA * 4 + ((M.bShifted >> i) & 1) * 2 + ((M.c >> i) & 1))) & 1;
                if (M.con1 & 0x18) {
                    const int edge = bit;
                    fill ^= edge;
                    bit = (M.con1 & 0x10) ? fill : fill | edge;
                }
                d |= bit << i;
            }
            oldA = a;
            if (d) any = 1;
            if (M.con0 & 0x100) { waiting = d;waitingAt = M.pointD;isWaiting = 1;M.pointD += step; }
        }
        if (M.con0 & 0x800) M.pointA += sign * M.modA;
        if (M.con0 & 0x400) M.pointB += sign * M.modB;
        if (M.con0 & 0x200) M.pointC += sign * M.modC;
        if (M.con0 & 0x100) M.pointD += sign * M.modD;
    }
    if (isWaiting) _Put(waitingAt,waiting);
    M.pointA &= 0x1FFFFE;M.pointB &= 0x1FFFFE;M.pointC &= 0x1FFFFE;M.pointD &= 0x1FFFFE;
    M.zero = !any;
}

#define AREA (0x8000)                                                               // They all happen in here, so they often overlap

int main(int argc,char *argv[]) {
    const int count = (argc > 1) ? atoi(argv[1]) : 1000000;
    seed = (argc > 2) ? atoi(argv[2]) : 1;
    bus.clock = BUS_PAL_CLOCK;bus.length = 227;
    bus.mask = BUS_CHIP_SIZE - 2;bus.high = 0x1F;
    bus.chip = calloc(1,BUS_CHIP_SIZE + 64);before = calloc(1,BUS_CHIP_SIZE + 64);after = calloc(1,BUS_CHIP_SIZE + 64);
    for (int i = 0;i < BUS_CHIP_SIZE;i += 4) *(uint32_t *)(bus.chip + i) = _Random();
    memcpy(after,bus.chip,BUS_CHIP_SIZE);
    static const uint16_t usual[] = { 0x09F0,0x0FCA,0x0FE2,0x07CA,0x0BCA,0x0B0A,0x0BFA,0x0DFC,0x0100,0x01FF,0x01F0,0x01AA,0x01CC,0x0D3C,0x0AFA };
    int failed = 0,times[3] = { 0,0,0 };
    for (int n = 0;n < count && failed < 10;n++) {
        const uint32_t r = _Random();
        alice.blit.con0 = (r & 3) ? (usual[(r >> 8) % 15] | ((r & 4) ? _Random() & 0xF000 : 0)) : _Random() & 0xFFFF;
        alice.blit.con1 = (r & 0x10) ? 0 : _Random() & 0xF002;
        if ((r & 0xE0) == 0) alice.blit.con1 |= ((r & 0x10000) ? 8 : 0x10) | (_Random() & 4);
        alice.blit.firstMask = (r & 0x20000) ? 0xFFFF : _Random();alice.blit.lastMask = (r & 0x40000) ? 0xFFFF : _Random();
        const bool isEnd = (r & 0xFF000000) == 0;                                   // Near the end of memory, and round it
        uint32_t *p[4] = { &alice.blit.pointA,&alice.blit.pointB,&alice.blit.pointC,&alice.blit.pointD };
        int16_t *m[4] = { &alice.blit.modA,&alice.blit.modB,&alice.blit.modC,&alice.blit.modD };
        for (int i = 0;i < 4;i++) { *p[i] = ((isEnd ? 0x1FFF00 : 0x8000 + AREA / 4) + _Random() % (AREA / 2)) & 0x1FFFFE;*m[i] = (int)(_Random() % 60) * 2 - 40; }
        if (r & 0x80000) *p[3] = (*p[(r >> 20) % 3] + (int)(_Random() % 9) * 2 - 8) & 0x1FFFFE; // Often almost on to itself
        alice.blit.a = _Random();alice.blit.b = _Random();alice.blit.c = _Random();alice.blit.bShifted = _Random();
        const int width = 1 + _Random() % 24,height = 1 + _Random() % 12;
        mine = alice;
        ALCBlitArea(width,height);
        _Slow(width,height);
        times[(alice.blit.con1 & 2) ? 1 : (alice.blit.con1 & 0x18) ? 2 : 0]++;
        const bool same = memcmp(bus.chip + 0x8000 - 0x4000,after + 0x8000 - 0x4000,AREA + 0x8000) == 0 &&
                          (!isEnd || memcmp(bus.chip,after,BUS_CHIP_SIZE) == 0) && alice.blit.zero == mine.blit.zero &&
                          alice.blit.pointA == mine.blit.pointA && alice.blit.pointB == mine.blit.pointB && alice.blit.pointC == mine.blit.pointC &&
                          alice.blit.pointD == mine.blit.pointD && alice.blit.a == mine.blit.a && alice.blit.c == mine.blit.c && alice.blit.bShifted == mine.blit.bShifted;
        if (!same) {
            failed++;
            printf("Blit %d : BLTCON0 %04X, BLTCON1 %04X, masks %04X %04X, %d x %d, zero %d %d\n",n,mine.blit.con0,mine.blit.con1,mine.blit.firstMask,mine.blit.lastMask,width,height,alice.blit.zero,mine.blit.zero);
            memcpy(after,bus.chip,BUS_CHIP_SIZE);
        }
    }
    if (memcmp(bus.chip,after,BUS_CHIP_SIZE) != 0) { printf("Memory is different\n");failed++; }
    printf("%d blits (%d upwards, %d filling), %d failed\n",count,times[1],times[2],failed);
    return failed != 0;
}
