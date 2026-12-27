// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      amiga_run.c
//      Purpose :   Time : events, lines, and frames against the clock.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU runs up to the next event. If something it does brings one nearer, its run is cut short.
//

#include <stdlib.h>
#include "storage_module.h"
#include "amiga_module.h"
#include "alice_module.h"
#include "lisa_module.h"
#include "paula_module.h"
#include "cia_module.h"
#include "floppy_module.h"
#include "gayle_module.h"
#include "akiko_module.h"
#include "display_module.h"
#include "sound_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

static int turbo = 1,spare = 0;                                                     // spare : of the CPU's cycles, less than a real one

int64_t KEEPINRAM(BUSTime)(void) {
    if (amiga.runsTo == 0) return amiga.cpuTime / AMI_CPU_CYCLES;
    return (amiga.cpuTime + ((turbo == 1) ? cpu.given - CPUCyclesLeft() : (cpu.given - CPUCyclesLeft()) / turbo)) / AMI_CPU_CYCLES;
}

int KEEPINRAM(BUSBeam)(void) {                                                      // (A game waiting for a line asks all the time.)
    int used = (amiga.runsTo == 0) ? 0 : cpu.given - cpu.cyc - cpu.saved;
    if (turbo != 1) used /= turbo;
    const int at = (int32_t)((uint32_t)amiga.cpuTime + used - (uint32_t)bus.lineStart * AMI_CPU_CYCLES) / AMI_CPU_CYCLES;
    return (at >= BUS_LINE) ? BUS_LINE - 1 : (at < 0) ? 0 : at;                     // (The CPU can be an instruction ahead.)
}

/**
 * @brief      When something is to be done. The CIAs' are in their own clocks, 5 colour clocks each.
 */
void KEEPINRAM(BUSSchedule)(BUSEVENT event,int64_t at) {
    if (event == EVENT_CIA) at = (at == CIA_NEVER) ? BUS_NEVER : at * 5;
    bus.due[event] = at;
    if (at < amiga.runsTo) CPUEndSoon();
}

//
//      How much slower the CPU's use of chip RAM is, for the display and the blitter. It needs every other clock at most, so it
//      only waits when bitplanes leave fewer than that. FS-UAE's times are the same, on average over a line.
//
#define CHIP_CYCLES         (12)                                                    // To use it, 7 more than an instruction counts,
#define WRITE_CYCLES        (9)                                                     // to write to it : the CPU goes on before it is done,
#define FETCH_CYCLES        (4)                                                     // and for a word of code, 2 more
#define OLD_CYCLES          (8)                                                     // A 68000 : 4 of its own, for any of them

void KEEPINRAM(BUSSetCosts)(void) {
    int scale = 16;                                                                 // Sixteenths
    if (alice.inWindow && ALCDMA(DMA_BITPLANES)) {
        const int region = alice.ddfStop - alice.ddfStart + 8,taken = ALCTakenClocks() - (ALCDMA(DMA_SPRITES) ? 16 : 0),left = region - taken;
        if (region > 0 && left < region / 2) {
            const int all = BUS_LINE - region + ((left > 0) ? left * 2 : 0);
            scale = BUS_LINE * 16 / ((all < 40) ? 40 : all);
        }
    }
    if (alice.blit.busy && !alice.blit.isWaiting) scale = (alice.dmacon & DMA_BLITTERFIRST) ? scale * 6 : scale * 9 / 4;
    static int last = 0;
    static bool wasOld = false;
    if (scale == last && wasOld == bus.isOld && cpu.fetchChip + cpu.fetchOther + cpu.chipWait != 0) return;
    last = scale;wasOld = bus.isOld;
    if (bus.isOld) {                                                                // Its own cycles have the usual time in them
        const int wait = OLD_CYCLES * scale / 16 - OLD_CYCLES;
        CPUSetCosts(wait,wait,wait,0);
        return;
    }
    CPUSetCosts(CHIP_CYCLES * scale / 16 - 5,WRITE_CYCLES * scale / 16 - 5,FETCH_CYCLES * scale / 16 - 2,2);
}

void KEEPINRAM(BUSSetIRQ)(int level) { CPUSetIRQ(level); }
void KEEPINRAM(BUSHoldIRQ)(void) { CPUHoldIRQ(); }

static void KEEPINRAM(_Do)(BUSEVENT event) {
    const int64_t now = amiga.cpuTime / AMI_CPU_CYCLES;
    switch (event) {
        case EVENT_COPPER:      ALCCopperEvent();break;
        case EVENT_BLITTER:     ALCBlitterEvent();break;
        case EVENT_KEYBOARD:    KEYEvent();break;
        case EVENT_DRIVE:       GAYEvent();break;
        case EVENT_CD:          AKIEvent();break;
        case EVENT_INTERRUPT:   PAUInterruptEvent();break;
        case EVENT_CIA:         CIARun(now / 5);BUSSchedule(EVENT_CIA,CIANext());break;
        default:                break;
    }
}

/**
 * @brief      Run a line : everything due in it, in order, with the CPU in between.
 */
static void KEEPINRAM(_RunLine)(void) {
    bus.due[EVENT_LINE] = bus.lineStart + BUS_LINE;
    ALCStartLine();
    BUSSetCosts();
    while (true) {
        BUSEVENT next = EVENT_LINE;
        for (int i = 1;i < EVENT_COUNT;i++) if (bus.due[i] < bus.due[next]) next = i;
        const int64_t gap = bus.due[next] * AMI_CPU_CYCLES - amiga.cpuTime;
        if (gap > 0) {
            amiga.runsTo = bus.due[next];
            const int done = CPUExecute((int)gap * turbo);
            amiga.runsTo = 0;
            if (turbo == 1) amiga.cpuTime += done;
            else { spare += done;amiga.cpuTime += spare / turbo;spare %= turbo; }
            if (done < (int)gap * turbo) continue;                                  // Cut short : something nearer
        }
        if (next == EVENT_LINE) break;
        _Do(next);
    }
    ALCEndLine();
    PAULine();
    CIATick(&cia2);
    bus.lineStart += BUS_LINE;
    if (bus.isSixty) bus.length ^= 227 ^ 228; else bus.length = 227;
}

/**
 * @brief      Run a frame, from the top. draw : show it.
 */
void KEEPINRAM(AMIRunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const int lines = ALCStartFrame();
    LSAStartFrame(draw);
    CTRFrame();
    PAUSetRequest(INT_VERTB);
    CIATick(&cia1);
    for (int y = 0;y < lines;y++) _RunLine();
    FLPFrame();GAYUpdate();
    if (bus.isCD) AKIUpdate();
    amiga.frames++;
}

// *******************************************************************************************
//
//                                      Against the clock
//
// *******************************************************************************************

#define FRAME_CLOCKS    ((uint64_t)(bus.isSixty ? 455 : 454) * BUS_LINES / 2)       // (NTSC's lines are 227 and a half)
#define SEEN_US         (16000)                                                     // Faster than real : drawn this often,
#define LATE_US         (40000)                                                     // and when late, this often

static int speed = 1;
static bool paused = false,drawNext = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static uint64_t startTime = 0,framesSince = 0;                                      // The next is due at the start + these
static AMISTATISTICS statistics;

//
//      Keep in step with the display, if its frames are as long as the Amiga's (or nearly) : each is begun a little
//      before the display gets to it. Drawing is quicker than that is shown, and later than the one before, so a
//      picture is never seen half drawn.
//
#define BEFORE_US       (1800)                                                      // Before the display's sync
#define NEARLY_US       (100)                                                       // How different they can be
#define NUDGE_US        (100)                                                       // The most a frame is moved

static void _KeepInStep(uint64_t due,uint32_t frameTime) {
    uint64_t sync;
    uint32_t period;
    statistics.outOfStep = -1;
    if (speed != 1 || !DSPGetSync(&sync,&period) || abs((int)period - (int)frameTime) > NEARLY_US) return;
    int late = (int)((int64_t)(due - sync) % (int)period) + BEFORE_US;              // How long after the ideal time
    late %= (int)period;
    if (late > (int)period / 2) late -= period;
    if (late < -(int)period / 2) late += period;
    statistics.outOfStep = abs(late);
    int move = -late / 8;
    if (move > NUDGE_US) move = NUDGE_US;
    if (move < -NUDGE_US) move = -NUDGE_US;
    if (move == 0) move = -late;
    startTime += move;
}

static void _StartAgain(void) { startTime = COMClockMicroseconds();framesSince = 0; }

void AMISetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > AMI_MAX_SPEED) ? AMI_MAX_SPEED : times;
    _StartAgain();
}
int AMIGetSpeed(void) { return speed; }
void AMISetTurbo(int times) { spare = 0;turbo = (times < 1) ? 1 : (times > 8) ? 8 : times; }
int AMIGetTurbo(void) { return turbo; }

void AMIPause(bool on) { paused = on;framesLeft = 0;_StartAgain(); }
bool AMIIsPaused(void) { return paused; }
void AMIRunFrames(uint32_t frames) { AMIPause(true);framesLeft = frames; }
uint32_t AMIFramesLeft(void) { return framesLeft; }
void AMIDrawNextFrame(void) { drawNext = true; }
AMISTATISTICS *AMIGetStatistics(void) { return &statistics; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 */
bool AMIUpdate(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (speed != 0) {
        const uint64_t frameTime = FRAME_CLOCKS * 1000000 / BUS_CLOCK;
        uint64_t due = startTime + framesSince * FRAME_CLOCKS * 1000000 / BUS_CLOCK / speed;
        if (now < due) return false;
        if (now - due > frameTime * 10) { _StartAgain();due = now; }                // Far too late : start again from here.
        _KeepInStep(due,frameTime);
        draw = now - due < frameTime || now - lastDrawn >= LATE_US;
    }
    if (speed != 1) draw = now - lastDrawn >= SEEN_US;
    if (!LSAReady()) draw = false;                                                  // Core 1 is still on the last one
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // Don't draw over its screen.
    const bool isShowing = DBGIsShowing();
    if (isShowing) draw = false; else if (wasShowing) LSARedraw();
    wasShowing = isShowing;
    #endif
    if (draw) { lastDrawn = now;statistics.drawn++; }
    AMIRunFrame(draw);
    if (FLPIsBusy()) STGLoading();                                                  // Flash the LED
    framesSince++;statistics.frames++;
    statistics.busy += COMClockMicroseconds() - now;
    if (framesLeft != 0) framesLeft--;
    return true;
}
