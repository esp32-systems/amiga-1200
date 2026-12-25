// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      paula.c
//      Purpose :   Paula : interrupts, the serial port, and which part gets each register.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#include <string.h>
#include "paula_module.h"
#include "alice_module.h"
#include "floppy_module.h"

PAULA paula;

static uint16_t _Set(uint16_t old,uint16_t d) { return (d & 0x8000) ? old | (d & 0x7FFF) : old & ~d; }

//
//      The CPU sees an interrupt a little after its bit is on. Programs that look at INTREQ for a bit whose interrupt is on as
//      well (Populous) need that, or the interrupt's own code always clears it first.
//
#define INTERRUPT_DELAY     (4)                                                     // Colour clocks

static int given = 0;                                                               // What the CPU has been told

static int KEEPINRAM(_Level)(void) {
    static const uint8_t levels[14] = { 1,1,1,2,3,3,3,4,4,4,4,5,5,6 };
    int level = 0;
    const uint32_t on = (paula.intena & 0x4000) ? paula.intena & paula.intreq & 0x3FFF : 0;
    if (on != 0) level = levels[31 - __builtin_clz(on)];                            // (The highest bit is the highest level.)
    return level;
}

static void KEEPINRAM(_Give)(int level) { given = level;BUSSetIRQ(level); }

static void KEEPINRAM(_Changed)(void) {
    const int level = _Level();
    if (level <= given) { _Give(level);if (level == 0) bus.due[EVENT_INTERRUPT] = BUS_NEVER; }
    else if (bus.due[EVENT_INTERRUPT] == BUS_NEVER) BUSSchedule(EVENT_INTERRUPT,BUSTime() + INTERRUPT_DELAY);
}

void KEEPINRAM(PAUInterruptEvent)(void) { bus.due[EVENT_INTERRUPT] = BUS_NEVER;_Give(_Level()); }

void KEEPINRAM(PAUSetRequest)(int interrupt) { paula.intreq |= 1 << interrupt;_Changed(); }

/**
 * @brief      A line that stays on until its own chip is told : it asks again if only Paula's bit is cleared.
 */
void KEEPINRAM(PAUSetLine)(int interrupt,bool on) {
    if (on) { paula.lines |= 1 << interrupt;PAUSetRequest(interrupt); } else paula.lines &= ~(1 << interrupt);
}

uint16_t KEEPINRAM(PAURead)(int reg) {
    switch (reg) {
        case 0x008: return 0;
        case 0x010: return paula.adkcon;
        case 0x012: case 0x014: return 0;                                           // Paddles
        case 0x016: return CTRReadPot();
        case 0x018: {                                                               // SERDATR : nothing comes in
            const bool isBusy = BUSTime() < paula.serialAt;
            return (isBusy ? 0 : 0x3000) | 0x0800 | ((paula.intreq & 0x0800) ? 0x4000 : 0);
        }
        case 0x01A: {                                                               // DSKBYTR
            FLPRun(BUSTime());
            const uint16_t d = (paula.disk.isByte ? 0x8000 : 0) | ((paula.disk.isOn && ALCDMA(DMA_DISK)) ? 0x4000 : 0) |
                               ((paula.disk.length & 0x4000) ? 0x2000 : 0) | ((paula.disk.word == paula.disk.sync) ? 0x1000 : 0) | paula.disk.byte;
            paula.disk.isByte = false;
            return d;
        }
        case 0x01C: return paula.intena;
        case 0x01E: return paula.intreq;
    }
    return 0xFFFF;
}

void KEEPINRAM(PAUWrite)(int reg,uint16_t d) {
    if (reg >= 0xA0 && reg < 0xE0) { AUDWrite((reg - 0xA0) >> 4,(reg & 15) >> 1,d);return; }
    switch (reg) {
        case 0x020: paula.disk.pointer = (paula.disk.pointer & 0xFFFF) | ((d & bus.high) << 16);break;
        case 0x022: paula.disk.pointer = (paula.disk.pointer & 0xFFFF0000) | (d & 0xFFFE);break;
        case 0x024:                                                                 // DSKLEN : it takes two the same to start
            if ((d & 0x8000) && (paula.disk.lastLength & 0x8000)) {
                FLPRun(BUSTime());                                                  // (What went by before isn't its)
                paula.disk.isOn = (d & 0x3FFF) != 0;paula.disk.isWriting = (d & 0x4000) != 0;
                paula.disk.length = d;
                paula.disk.isSynced = paula.disk.isWriting || !(paula.adkcon & 0x0400);
                if (paula.disk.isWriting) FLPStartWriting();
                if (!paula.disk.isOn) PAUSetRequest(INT_DSKBLK);
            }
            if (!(d & 0x8000)) {
                if (paula.disk.isOn && paula.disk.isWriting) FLPStopWriting();
                paula.disk.isOn = false;paula.disk.length = d;
            }
            paula.disk.lastLength = d;
            break;
        case 0x026: break;
        case 0x030:                                                                 // SERDAT : sent, to nowhere
            paula.serialAt = BUSTime() + (int64_t)((paula.serialPeriod & 0x7FFF) + 1) * 10;
            break;
        case 0x032: paula.serialPeriod = d;break;
        case 0x034: CTRWritePot(d);break;
        case 0x036: CTRTestCounters(d);break;
        case 0x07E: paula.disk.sync = d;break;
        case 0x09A: paula.intena = _Set(paula.intena,d);BUSHoldIRQ();_Changed();break;
        case 0x09C: paula.intreq = _Set(paula.intreq,d) | paula.lines;BUSHoldIRQ();_Changed();break;
        case 0x09E: paula.adkcon = _Set(paula.adkcon,d);break;
    }
}

uint16_t PAUDiskWriteWord(void) {
    const uint16_t d = BUSChip16(paula.disk.pointer);
    paula.disk.pointer = (paula.disk.pointer + 2) & bus.mask;
    paula.disk.length = (paula.disk.length & 0xC000) | ((paula.disk.length - 1) & 0x3FFF);
    if ((paula.disk.length & 0x3FFF) == 0) paula.disk.isOn = false;
    return d;
}

/**
 * @brief      A word from the disk, into memory if it is wanted.
 */
bool PAUDiskWord(uint16_t d) {
    if (!paula.disk.isOn || paula.disk.isWriting || !paula.disk.isSynced || !ALCDMA(DMA_DISK)) return false;
    BUSSetChip16(paula.disk.pointer,d);
    paula.disk.pointer = (paula.disk.pointer + 2) & bus.mask;
    paula.disk.length = (paula.disk.length & 0xC000) | ((paula.disk.length - 1) & 0x3FFF);
    if ((paula.disk.length & 0x3FFF) == 0) { paula.disk.isOn = false;PAUSetRequest(INT_DSKBLK); }
    return true;
}

void PAUChangedDMA(uint16_t was) { AUDChangedDMA(was); }
void PAUSetFilter(bool on) { AUDSetFilter(on); }

void KEEPINRAM(PAULine)(void) {
    if (paula.serialAt != 0 && bus.lineStart >= paula.serialAt) { paula.serialAt = 0;PAUSetRequest(INT_TBE); }
    FLPLine();
    AUDLine();
}

void PAUReset(void) {
    memset(&paula,0,sizeof(paula));
    AUDReset();
    _Give(0);
}
