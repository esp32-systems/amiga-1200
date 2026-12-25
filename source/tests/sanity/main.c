// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The sanity check : can the board do what an A1200 does ?
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      "Times an A1200" is the 68020's cycles done, by its own count of them, against 14.19 million a second. That
//      count has a wait of 5 for each use of chip RAM, and 4 for each word of code not in the cache.
//

#include <string.h>
#include "amiga.h"
#include "cpu_module.h"
#include "work.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#endif

#define CHIP_SIZE       (0x200000)
#define LINE_CYCLES     (908)
#define LINES           (15625)

extern const uint8_t programs[];
extern const uint32_t programs_size;

static uint8_t *chip;
static uint32_t _Read(uint32_t a,int size) { return 0; }
static void _Write(uint32_t a,uint32_t d,int size) { }
static const CPUMACHINE machine = { _Read,_Write,NULL,NULL };

static const struct { const char *name;uint32_t start; } tests[] = {
    { "short loop",0x1000 },{ "ordinary",0x1100 },{ "copying",0x1200 },{ "multiplying",0x1300 },{ "200K, no loops",0x100000 } };
#define TESTS           (5)

static void _Poke16(uint32_t a,uint16_t d) { *(uint16_t *)(chip + a) = d; }

static void _Start(int n) {
    for (int i = 0;i < CHIP_SIZE;i += 2) _Poke16(i,(i * 7 + (i >> 8)) & 0x707);
    for (uint32_t i = 0;i < programs_size;i += 2) _Poke16(0x1000 + i,(programs[i] << 8) | programs[i + 1]);
    static const uint16_t block[] = { 0x2010,0xD0A8,0x0004,0x2140,0x0008,0x3202,0xE649,0xB141,0x6702,0x5282,0x4A81,0x6A02,0x5383,0x1141,0x000C };
    uint32_t at = 0x100000;                                                         // move.l (a0),d0 ; add.l 4(a0),d0 ; move.l d0,8(a0) ;
    while (at < 0x132000) for (int i = 0;i < 15;i++,at += 2) _Poke16(at,block[i]);  // move.w d2,d1 ; lsr.w #3,d1 ; eor.w d0,d1 ; beq ; ...
    _Poke16(at,0x4EF9);_Poke16(at + 2,0x0010);_Poke16(at + 4,0);                    // jmp $100000
    _Poke16(0,0);_Poke16(2,0x8000);_Poke16(4,tests[n].start >> 16);_Poke16(6,tests[n].start);
    CPUReset();
    cpu.cacr = 1;cpu.chipWait = 5;cpu.fetchFull = 4;cpu.fetchLoop = 0;cpu.fetchCost = 4;
    cpu.r[8] = 0x20000;for (int i = 0;i < 8;i++) cpu.r[i] = i * 0x01010101;
}

static uint32_t _Sum(void) {
    uint32_t sum = 0;
    for (int i = 0;i < CHIP_SIZE;i += 4) sum = sum * 31 + *(uint32_t *)(chip + i);
    for (int i = 0;i < 16;i++) sum = sum * 31 + cpu.r[i];
    return sum;
}

static void _Time(int n) {
    _Start(n);
    int total = 14187580 / 2;
    uint64_t start = COMClockMicroseconds();
    CPUExecute(total);
    const uint32_t flat = COMClockMicroseconds() - start;
    _Start(n);
    start = COMClockMicroseconds();
    int left = 0;
    for (int i = 0;i < LINES / 2;i++) { left += LINE_CYCLES;if (left > 0) left -= CPUExecute(left); }
    const uint32_t stopped = COMClockMicroseconds() - start;
    LOG("SANITY %-15s : %3u.%02u times an A1200 flat out. Stopped at each line %3u%% of core 0  (%08X)",tests[n].name,
        (unsigned)(500000 / flat),(unsigned)(50000000ULL / flat % 100),(unsigned)(stopped / 5000),(unsigned)_Sum());
}

/**
 * @brief      Random instructions, in the same 64K over and over, and a sum of the registers after each. The board and the
 *             PC must give the same.
 */
static void _Random(void) {
    uint32_t seed = 12345,sum = 0,count = 0;
    #define NEXTRANDOM() (seed ^= seed << 13,seed ^= seed >> 17,seed ^= seed << 5,seed)
    CPUShowChip(false);
    for (int i = 0;i < 256;i++) CPUSetPages(i,1,chip,chip);
    for (int run = 0;run < 3000;run++) {
        for (int i = 0;i < 0x10000;i += (run == 0) ? 2 : 64) _Poke16(i,NEXTRANDOM() >> 8);
        for (int v = 0;v < 256;v++) { _Poke16(v * 4,0);_Poke16(v * 4 + 2,0x400 + v * 4);_Poke16(0x400 + v * 4,0x4E73); }
        for (int i = 0x4000;i < 0x4400;i += 2) { uint16_t op;do op = NEXTRANDOM() >> 8; while (CPUInstructionName(op) == NULL);_Poke16(i,op); }
        CPUSetSR(0x2700);
        for (int i = 0;i < 16;i++) cpu.r[i] = NEXTRANDOM();
        cpu.r[15] &= 0xFFFFFE;cpu.vbr = 0;cpu.stopped = cpu.halted = false;
        CPUSetPC(0x4000);
        for (int i = 0;i < 200 && !cpu.stopped && !cpu.halted;i++) {
            CPUExecute(1);count++;
            sum = sum * 31 + CPUGetSR() + CPUGetPC();
            for (int r = 0;r < 16;r++) sum = sum * 31 + cpu.r[r];
        }
    }
    for (int i = 0;i < 0x10000;i += 4) sum = sum * 31 + *(uint32_t *)(chip + i);
    LOG("SANITY %u random instructions : %08X",(unsigned)count,(unsigned)sum);
    CPUSetPages(0,256,NULL,NULL);CPUShowChip(true);
}

static uint8_t *lineData;                                                           // Lines for core 1 to draw
static volatile uint32_t linesMade = 0,linesDrawn = 0,drawTime = 0,soundTime = 0;
static volatile int drawPlanes,drawBytes,drawScale;
static volatile bool drawHAM;
#define RING            (32)
#define LINE_BYTES      (8 * 160)

static void _DrawNext(void) {
    const uint32_t n = linesDrawn;
    const uint64_t start = COMClockMicroseconds();
    uint8_t *row = DSPRowBuffer();
    const uint32_t from = COMClockMicroseconds();
    WRKDrawLine(lineData + (n % RING) * LINE_BYTES,row,drawPlanes,drawBytes,drawScale,drawHAM);
    DSPRowOutput(row,160 * 3,960 * 3,(n % 240) * 3,3);
    drawTime += (uint32_t)COMClockMicroseconds() - from;
    static int16_t sound[8];
    const uint32_t before = COMClockMicroseconds();
    WRKSound(chip,sound,4);                                                         // (3.07 a line, really)
    soundTime += (uint32_t)COMClockMicroseconds() - before;
    linesDrawn = n + 1;
}

#ifndef RUNTIME
static void _DrawTask(void *p) {
    while (true) { if (linesDrawn != linesMade) _DrawNext(); else taskYIELD(); }
}
#endif

/**
 * @brief      A second of a machine : so many lines, each with the CPU, a blit, and a copy for core 1.
 */
static void _Machine(const char *name,int test,int planes,int bytes,int scale,bool ham,int blitWords) {
    _Start(test);
    drawPlanes = planes;drawBytes = bytes;drawScale = scale;drawHAM = ham;drawTime = 0;soundTime = 0;
    const uint32_t first = linesMade;
    uint32_t cpuTime = 0,blitTime = 0,copyTime = 0,late = 0;
    const uint64_t start = COMClockMicroseconds();
    int left = 0;
    for (int i = 0;i < LINES;i++) {
        uint32_t t = COMClockMicroseconds();
        left += LINE_CYCLES;if (left > 0) left -= CPUExecute(left);
        uint32_t u = COMClockMicroseconds();cpuTime += u - t;
        if (i % 16 == 0 && blitWords != 0) WRKBlit(chip,(i / 16) % 3,16,blitWords);
        t = COMClockMicroseconds();blitTime += t - u;
        if (planes != 0 && i % 313 < 256) {
            if (linesMade - linesDrawn >= RING) late++;                             // (It is never waited for.)
            else {
                WRKCopyLine(chip + (i % 256) * 40,lineData + (linesMade % RING) * LINE_BYTES,planes,bytes);
                linesMade++;
                #ifdef RUNTIME
                _DrawNext();
                #endif
            }
        }
        copyTime += (uint32_t)COMClockMicroseconds() - t;
    }
    const uint32_t us = COMClockMicroseconds() - start;
    LOG("SANITY %-26s : core 0 %3u%% (CPU %u, blitter %u, copying %u), drawing %u.%uus a line and sound %u.%uus, of 78",name,(unsigned)(us / 10000),
        (unsigned)(cpuTime / 10000),(unsigned)(blitTime / 10000),(unsigned)(copyTime / 10000),(unsigned)(drawTime / (linesDrawn - first)),(unsigned)(drawTime * 10ULL / (linesDrawn - first) % 10),
        (unsigned)(soundTime / (linesDrawn - first)),(unsigned)(soundTime * 10ULL / (linesDrawn - first) % 10));
}

static void _Blits(void) {
    static const char *names[] = { "clear","copy, shifted","cookie cut" };
    static const int real[] = { 3547,1773,887 };                                    // Thousand words a second, a real one's
    for (int k = 0;k < 3;k++) {
        const uint64_t start = COMClockMicroseconds();
        for (int i = 0;i < 20;i++) WRKBlit(chip,k,256,20);
        const uint32_t us = COMClockMicroseconds() - start;
        const uint32_t rate = 20ULL * 256 * 20 * 1000 / us;
        LOG("SANITY blitter, %-13s : %5u thousand words a second, so %u%% of core 0 if it never stopped",names[k],(unsigned)rate,(unsigned)(real[k] * 100 / rate));
    }
}

int MAINPROGRAM(void) {
    DSPInitialise();
    #ifdef RUNTIME
    chip = malloc(CHIP_SIZE + 64);
    lineData = malloc(RING * LINE_BYTES);
    #else
    chip = heap_caps_aligned_alloc(64,CHIP_SIZE + 64,MALLOC_CAP_SPIRAM);
    lineData = heap_caps_malloc(RING * LINE_BYTES,MALLOC_CAP_INTERNAL);
    #endif
    if (chip == NULL || lineData == NULL || !CPUInitialise(&machine,chip,CHIP_SIZE)) { LOG("SANITY not enough memory");return 1; }
    WRKInitialise();
    #ifndef RUNTIME
    LOG("SANITY internal memory free : %d",(int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    xTaskCreatePinnedToCore(_DrawTask,"draw",4096,NULL,1,NULL,1);
    #endif
    while (COMAppRunning()) {
        for (int n = 0;n < TESTS;n++) _Time(n);
        _Random();
        _Blits();
        _Machine("ordinary, 5 planes",1,5,40,3,false,20);
        _Machine("ordinary, 8 planes high",1,8,80,1,false,20);
        _Machine("ordinary, HAM8 high",1,8,80,1,true,20);
        _Machine("no loops, 8 planes high",4,8,80,1,false,20);
        _Machine("short loop, 8 planes high",0,8,80,1,false,20);
        LOG("SANITY end");
        for (int i = 0;i < 20 && COMAppRunning();i++) { COMUpdate();COMWait(10); }
        #ifdef RUNTIME
        return 0;
        #endif
    }
    return 0;
}
