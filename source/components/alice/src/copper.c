// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      copper.c
//      Purpose :   The copper.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It runs ahead in its line, as what it changes in the picture is kept with where it was. It stops, till the CPU has
//      caught up, before a write that a program could notice : the blitter, interrupts, sound and so on.
//

#include "alice_module.h"

//
//      Which writes the CPU can't notice. Registers $080-$1FE, but for the few below.
//
static bool KEEPINRAM(_IsAhead)(int reg) {
    if (reg < 0x80 || reg == 0x096 || (reg >= 0x09A && reg < 0xE0)) return false;
    return reg != 0x88 && reg != 0x8A;
}

//
//      The copper has every other clock, and not those that bitplanes take. This is the next it can use.
//
static int KEEPINRAM(_Slot)(int at) {
    at = (at + 1) & ~1;
    if (!alice.inWindow || !ALCDMA(DMA_BITPLANES)) return at;
    const int planes = (alice.bplcon0 & 0x10) ? 8 : (alice.bplcon0 >> 12) & 7;
    const bool isHigh = (alice.bplcon0 & 0x8000) != 0,isSuper = (alice.bplcon0 & 0x40) != 0;
    if (planes <= (isSuper ? 1 : isHigh ? 2 : 4) || (alice.fmode & 3) != 0) return at;            // (Wide fetches leave gaps.)
    while (at >= alice.ddfStart && at < alice.ddfStop + 8) {
        const int in = (at - alice.ddfStart) & 7;                                   // Low : planes 5 to 8 have clocks 6,2,4 and 0
        const bool taken = isSuper || (isHigh ? (planes >= 4 || (in & 3) == 2) : (in == 6 || (in == 2 && planes >= 6) || (in == 4 && planes >= 7) || planes == 8));
        if (!taken) break;
        at += 2;
    }
    return at;
}

/**
 * @brief      Has the beam got to where a wait or skip says ?
 */
static bool KEEPINRAM(_Reached)(int beam) {
    const int v = alice.line & 0xFF,mask = ((alice.copperMask >> 8) & 0x7F) | 0x80,want = (alice.copperWait >> 8) & mask;
    if ((v & mask) != want) return (v & mask) > want;
    const int h = alice.copperMask & 0xFE;
    return (beam & h) >= (alice.copperWait & h);
}

static void KEEPINRAM(_Run)(void) {
    while (true) {
        if (alice.copper == COPPER_STOPPED || !ALCCopperCanRun()) return;
        if (alice.copperJump != 0) { alice.copperPC = alice.copperList[alice.copperJump - 1];alice.copperJump = 0; }
        if (alice.copper == COPPER_BLITTER) { if (alice.blit.busy) return;alice.copper = COPPER_RUNNING; }
        if (alice.copper == COPPER_WAITING) {
            int at = alice.copperAt;
            if ((alice.copperMask & 0xFE) == 0xFE && at < (alice.copperWait & 0xFE) && !_Reached(at)) at = alice.copperWait & 0xFE;
            while (at < BUS_LINE && !_Reached(at)) at += 2;
            if (at >= BUS_LINE) return;                                             // Not in this line
            alice.copperAt = _Slot(at - 2) + 2;                                     // (It wakes in the one before, if that is free.)
            alice.copper = COPPER_RUNNING;
            if (!(alice.copperMask & 0x8000) && alice.blit.busy) { alice.copper = COPPER_BLITTER;return; }
        }
        const int first = _Slot(alice.copperAt),second = _Slot(first + 2);
        if (second >= BUS_LINE - 1) { alice.copperAt = BUS_LINE;return; }           // The rest is in the next line
        const uint16_t a = BUSChip16(alice.copperPC),b = BUSChip16(alice.copperPC + 2);
        alice.copperPC += 4;alice.copperAt = second + 2;
        if (!(a & 1)) {                                                             // MOVE
            const int reg = a & 0x1FE;
            if (reg < 0x80 && (!alice.copperDanger || (bus.isOld && reg < 0x40))) { alice.copper = COPPER_STOPPED;return; } // (Even if it is skipped : Paradroid 90)
            if (alice.copperSkip) { alice.copperSkip = false;continue; }
            if (_IsAhead(reg)) { ALCWrite(reg,b,second);continue; }
            alice.copperPending = true;alice.copperRegister = reg;alice.copperData = b;
            BUSSchedule(EVENT_COPPER,bus.lineStart + second);
            return;
        }
        alice.copperWait = a;alice.copperMask = b;
        if (b & 1) {                                                                // SKIP
            alice.copperSkip = _Reached(alice.copperAt) && ((b & 0x8000) || !alice.blit.busy);
        } else {
            alice.copperSkip = false;
            alice.copper = COPPER_WAITING;alice.copperAt += 2;                      // (It takes one more before it looks.)
        }
    }
}

bool KEEPINRAM(ALCCopperCanRun)(void) { return ALCDMA(DMA_COPPER); }

void KEEPINRAM(ALCCopperStartLine)(void) { alice.copperAt = 0;_Run(); }

/**
 * @brief      It can go on again, from now.
 */
void KEEPINRAM(ALCCopperLine)(void) {
    if (alice.copperPending) return;
    const int beam = BUSBeam();
    if (alice.copperAt >= BUS_LINE || alice.copperAt < beam) alice.copperAt = beam;
    _Run();
}

void KEEPINRAM(ALCCopperEvent)(void) {
    BUSSchedule(EVENT_COPPER,BUS_NEVER);
    if (!alice.copperPending) return;
    alice.copperPending = false;
    const int at = alice.copperAt;
    ALCWrite(alice.copperRegister,alice.copperData,BUSBeam());
    if (alice.copperPending) return;                                                // (That was a jump, and it has run.)
    if (alice.copperAt == at) _Run();
}

/**
 * @brief      Start a list, now. With its DMA off it only gets the address when that comes on : a game can change the list till
 *             then (F1 Challenge, or the one before would run and undo its display).
 */
void ALCCopperJump(int list) {
    alice.copperPC = alice.copperList[list];alice.copperJump = ALCCopperCanRun() ? 0 : list + 1;
    alice.copper = COPPER_RUNNING;
    alice.copperSkip = alice.copperPending = false;
    BUSSchedule(EVENT_COPPER,BUS_NEVER);
    alice.copperAt = (alice.line < 0) ? 0 : BUSBeam() + 2;
    if (alice.line >= 0) _Run();
}
