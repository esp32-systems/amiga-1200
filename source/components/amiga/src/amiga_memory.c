// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      amiga_memory.c
//      Purpose :   The memory map : RAM, ROM, the CIAs, the chips, and autoconfig.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      000000  Chip RAM, 2MB (the ROM is here at reset)        DA0000  Gayle : IDE, and its registers
//      200000  Fast RAM, up to 8MB, where Kickstart puts it    DE0000  Gayle's identity
//      BFD000  CIA B, even bytes                               DF0000  The custom chips (at every 512)
//      BFE001  CIA A, odd bytes                                E80000  Autoconfig
//      E00000  The ROM again                                   F80000  Kickstart
//
//      A CD32 is an A1200 with Akiko at B80000, its other ROM at E00000, and no Gayle.
//
//      An A500 has 512K of chip RAM, which is there four times, or 1MB, there twice. It has 512K more at C00000, and no Gayle.
//

#include <string.h>
#include "amiga_module.h"
#include "alice_module.h"
#include "paula_module.h"
#include "cia_module.h"
#include "gayle_module.h"
#include "floppy_module.h"
#include "folder_module.h"
#include "akiko_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

AMIMACHINE amiga;
CHIPSET bus;

static uint32_t wantedFast = 0;
static uint32_t wantedChip = AMI_OLD_CHIP;
static bool wantsNTSC = false;
static int wantedModel = 1200;
static int folderPage;                                                              // Where the directory drive's board is, or 0
static bool folderIsConfigured;
static bool fastIsConfigured;                                                       // Kickstart has said where it is

// *******************************************************************************************
//
//                                      Autoconfig : fast RAM, and the directory drive
//
// *******************************************************************************************

//
//      A board shows its registers a nibble at a time, in the top of each even byte, all but the first inverted.
//
static uint8_t _ReadConfig(uint32_t a) {
    const bool isFast = amiga.fastSize != 0 && !fastIsConfigured;                   // They take turns
    if (!isFast && (!FOLIsThere() || folderIsConfigured)) return 0xFF;
    const int size = (amiga.fastSize == 0x800000) ? 0 : (amiga.fastSize == 0x400000) ? 7 : (amiga.fastSize == 0x200000) ? 6 : 5;
    static const uint8_t rest[] = { 0x51,0xC0,0,0x07,0xDB,0,0,0,1 };                // Product, flags, -, maker (2011), serial 1
    static const uint8_t folder[] = { 0x52,0,0,0x07,0xDB,0,0,0,2,0,FOL_ROM_AT };    // Its own, and where its ROM is
    const int n = (a & 0xFF) >> 1;                                                  // Which nibble
    uint8_t value;
    if (n < 2) value = isFast ? 0xE0 | size : 0xD1;                                 // (RAM, or 64K with a ROM)
    else if (isFast) value = (n / 2 <= 9) ? ~rest[n / 2 - 1] : 0xFF;
    else value = (n / 2 <= 11) ? ~folder[n / 2 - 1] : 0xFF;
    return ((n & 1) ? value << 4 : value) | 0x0F;
}

static void _WriteConfig(uint32_t a,uint8_t d) {
    const bool isFast = amiga.fastSize != 0 && !fastIsConfigured,isFolder = !isFast && FOLIsThere() && !folderIsConfigured;
    if ((!isFast && !isFolder) || ((a & 0xFF) != 0x4C && (a & 0xFF) != 0x48)) return;
    if (isFast) fastIsConfigured = true; else folderIsConfigured = true;
    if ((a & 0xFF) == 0x4C) return;                                                 // "Go away"
    if (isFolder) { folderPage = d;CPUSetPages(d,1,FOLGetBoard(),NULL);LOG("The directory drive is at %02X0000",d);return; }
    LOG("Fast RAM : %dK at %02X0000",(int)(amiga.fastSize >> 10),d);
    if (d >= 0x20 && d + (amiga.fastSize >> 16) <= 0xA0) CPUSetPages(d,amiga.fastSize >> 16,amiga.fast,amiga.fast);
}

// *******************************************************************************************
//
//                                      What isn't memory
//
// *******************************************************************************************

//
//      The CIAs run from the E clock, a tenth of the 68000's : an access waits for it.
//
static int64_t KEEPINRAM(_WaitForE)(void) {
    const int turbo = AMIGetTurbo();                                                // (The wait is as long however quick the CPU is.)
    const int64_t cycles = amiga.cpuTime + ((amiga.runsTo != 0) ? (cpu.given - CPUCyclesLeft()) / turbo : 0);
    const int into = (int)(cycles % 20);
    CPUTakeCycles((20 - into + 20) * turbo);
    return (cycles - into) / 20 + 1;
}

static uint32_t KEEPINRAM(_ReadCIA)(uint32_t a,int size) {
    const int reg = (a >> 8) & 15;
    const bool isA = !(a & 0x1000),isB = !(a & 0x2000);
    uint32_t even = 0xFF,odd = 0xFF;
    const int64_t now = _WaitForE();
    if (isB && (size > 1 || !(a & 1))) even = CIARead(&cia2,reg,now);
    if (isA && (size > 1 || (a & 1))) odd = CIARead(&cia1,reg,now);
    BUSSchedule(EVENT_CIA,CIANext());                                               // (In its own clocks : see BUSSchedule)
    return (size == 1) ? ((a & 1) ? odd : even) : (even << 8) | odd;
}

static void KEEPINRAM(_WriteCIA)(uint32_t a,uint32_t d,int size) {
    const int reg = (a >> 8) & 15;
    const int64_t now = _WaitForE();
    if (!(a & 0x2000) && (size > 1 || !(a & 1))) CIAWrite(&cia2,reg,(size > 1) ? d >> 8 : d,now);
    if (!(a & 0x1000) && (size > 1 || (a & 1))) CIAWrite(&cia1,reg,d,now);
    BUSSchedule(EVENT_CIA,CIANext());
}

//
//      An A500 looks at less of an address : the CIAs are in all of A00000-BFFFFF, and the custom chips in C80000-D7FFFF and
//      DE0000 too (pictures/memory.py).
//
static uint32_t KEEPINRAM(_OldAddress)(uint32_t a) {
    const int page = a >> 16;
    if (page >= 0xA0 && page < 0xC0) return a | 0xBF0000;
    if ((page >= 0xC8 && page < 0xD8) || page == 0xDE) return a | 0xDF0000;
    return (page == 0xDA) ? 0xD80000 : a;                                           // (No Gayle : there is nothing at D8)
}

static uint32_t KEEPINRAM(_Read16)(uint32_t a) {
    switch (a >> 16) {
        case 0xBF:  return _ReadCIA(a,2);
        case 0xDA:  return bus.isCD ? 0 : GAYRead(a,2);
        case 0xDE:  return bus.isCD ? 0 : GAYReadIdentity(a) << 8;
        case 0xDF:  cpu.cyc -= cpu.chipWait - cpu.counted;return ALCRead(a & 0x1FE);          // (All of the 64K : Dennis uses $DF009C)
        case 0xE8:  return (_ReadConfig(a) << 8) | 0xFF;
    }
    return 0;
}

static void KEEPINRAM(_Write16)(uint32_t a,uint32_t d) {
    switch (a >> 16) {
        case 0xBF:  _WriteCIA(a,d,2);break;
        case 0xDA:  if (!bus.isCD) GAYWrite(a,d,2);break;
        case 0xDE:  GAYWriteIdentity(a);break;
        case 0xDF:  CPUTakeCycles(cpu.chipWait - cpu.counted);ALCWrite(a & 0x1FE,d,BUSBeam());break;
        case 0xE8:  _WriteConfig(a,d >> 8);break;
    }
}

static uint32_t KEEPINRAM(_Read)(uint32_t a,int size) {
    if (bus.isOld) a = _OldAddress(a);
    if ((a >> 16) == 0xB8 && bus.isCD) return AKIRead(a,size);
    if (size == 4 && (a & 0xFFF1FE) == 0xDFF004) {                                  // The beam : many games wait for a line with this
        cpu.cyc -= (cpu.chipWait - cpu.counted) * 2;
        const uint32_t h = ALCRead(4);
        return (h << 16) | ((alice.line & 0xFF) << 8) | BUSBeam();
    }
    if (size == 4) { const uint32_t h = _Read16(a);return (h << 16) | _Read16(a + 2); }
    if (size == 2) return _Read16(a);
    const int page = a >> 16;
    if (page == 0xBF) return _ReadCIA(a,1);
    if (page == 0xDA) return bus.isCD ? 0 : GAYRead(a,1);
    const uint32_t v = _Read16(a & ~1);
    return (a & 1) ? v & 0xFF : v >> 8;
}

static void KEEPINRAM(_Write)(uint32_t a,uint32_t d,int size) {
    if (folderPage != 0 && (int)(a >> 16) == folderPage) { if (size == 4) FOLWrite(a,d);return; }
    if (bus.isOld) a = _OldAddress(a);
    if ((a >> 16) == 0xB8 && bus.isCD) { AKIWrite(a,d,size);return; }
    if (size == 4) { _Write16(a,d >> 16);_Write16(a + 2,d & 0xFFFF);return; }
    if (size == 2) { _Write16(a,d);return; }
    const int page = a >> 16;
    if (page == 0xBF) _WriteCIA(a,d,1);
    else if (page == 0xDA) { if (!bus.isCD) GAYWrite(a,d,1); }
    else _Write16(a & ~1,(d << 8) | d);                                             // (A byte is on both halves of the bus.)
}

// *******************************************************************************************
//
//                                          The map
//
// *******************************************************************************************

/**
 * @brief      The ROM over chip RAM, or not. Writes always go to the RAM.
 */
void AMISetOverlay(bool on) {
    amiga.overlay = on;
    const int pages = amiga.chipSize >> 16;
    for (int i = 0;i < 32;i += pages) CPUSetPages(i,pages,bus.chip,bus.chip);
    if (on) CPUSetPages(0,8,amiga.rom,bus.chip);
    CPUShowChip(!on);
    CPUSetPC(CPUGetPC());                                                           // (It may be running there.)
}

//
//      A program that goes wrong can run off the end of its memory. The CPU only looks for that each time it is started, so there
//      is some spare after all of them : more than it can do in a line at 8 times the speed.
//
#define SPARE               (0x4000)

static uint8_t *_Allocate(uint32_t size) {
    size += SPARE;
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_aligned_calloc(64,1,size,MALLOC_CAP_SPIRAM);
    #endif
}

/**
 * @brief      Kickstart, from its file : bytes in the Amiga's order. 256K ones are there twice.
 *
 * @return     false if it isn't one
 */
bool AMISetROM(const uint8_t *rom,uint32_t size) {
    if (size == AMI_ROM_SIZE * 2) {                                                 // A CD32's : its other one is the second half
        if (amiga.extra == NULL && (amiga.extra = _Allocate(AMI_ROM_SIZE)) == NULL) return false;
        for (uint32_t i = 0;i < AMI_ROM_SIZE;i += 2) *(uint16_t *)(amiga.extra + i) = (rom[AMI_ROM_SIZE + i] << 8) | rom[AMI_ROM_SIZE + i + 1];
        size = AMI_ROM_SIZE;
    }
    if (size != AMI_ROM_SIZE && size != AMI_ROM_SIZE / 2) { LOG("A ROM of %d bytes ?",(int)size);return false; }
    uint32_t sum = 0;                                                               // The longs add up to $FFFFFFFF, with carries
    for (uint32_t i = 0;i < size;i += 4) {
        const uint32_t v = ((uint32_t)rom[i] << 24) | (rom[i + 1] << 16) | (rom[i + 2] << 8) | rom[i + 3];
        sum += v;if (sum < v) sum++;
    }
    if (sum != 0xFFFFFFFF) LOG("The ROM's checksum is wrong (%08X)",(unsigned)sum); // (Changed ones can work.)
    for (uint32_t i = 0;i < AMI_ROM_SIZE;i += 2) *(uint16_t *)(amiga.rom + i) = (rom[i % size] << 8) | rom[i % size + 1];
    return true;
}

int AMIGetModel(void) { return wantedModel; }
void AMISetModel(int model) { wantedModel = (model == 500 || model == 32) ? model : 1200; }
uint32_t AMIGetFast(void) { return wantedFast; }

bool AMISetFast(uint32_t size) { wantedFast = size;return true; }
bool AMIGetNTSC(void) { return wantsNTSC; }
void AMISetNTSC(bool on) { wantsNTSC = on; }
int AMIGetChip(void) { return wantedChip >> 10; }
void AMISetChip(int kilobytes) { wantedChip = (kilobytes == 1024) ? AMI_OLD_CHIP * 2 : AMI_OLD_CHIP; }

static bool isCIAInterrupting = false;
void BUSPortsChanged(void) { PAUSetLine(INT_PORTS,isCIAInterrupting || GAYIsInterrupting() || AKIIsInterrupting()); }
static void _SetInterruptA(bool on,bool early) { isCIAInterrupting = on;BUSPortsChanged(); }
static void _SetInterruptB(bool on,bool early) { PAUSetLine(INT_EXTER,on); }
static uint8_t _ReadA(void) { return (CIAOutA(&cia1) & cia1.directionA) | (~cia1.directionA & (CTRFire() | FLPReadSignals() | 3)); }
static uint8_t _ReadAB(void) { return CIAOutB(&cia1); }                             // The parallel port : nothing there
static uint8_t _ReadB(void) { return CIAOutA(&cia2); }                              // Serial and parallel signals, all off
static uint8_t _ReadBB(void) { return CIAOutB(&cia2); }

static void _ChangedA(void) {
    const uint8_t a = CIAOutA(&cia1);
    CTRClock(a & 0xC0);
    if (bus.isCD) {                                                                 // There that pin mutes the CD, and the ROM goes the first time
        if (amiga.overlay) AMISetOverlay(false);
        AKISetMute(!(a & 1));
    } else if (((a & 1) != 0) != amiga.overlay) AMISetOverlay((a & 1) != 0);
    PAUSetFilter(!(a & 2));                                                         // The power light : bright is the filter on
}
void KEEPINRAM(FLPIndexHole)(void) { CIAFlag(&cia2,4); }
static void _ChangedB(void) { FLPWriteSignals(CIAOutB(&cia2)); }

static void _ResetDevices(void) {                                                   // RESET, or the start of it all
    CIAReset(&cia1);CIAReset(&cia2);isCIAInterrupting = false;
    BUSSchedule(EVENT_CIA,BUS_NEVER);
    ALCReset();PAUReset();GAYReset();AKIReset();FLPReset();KEYReset();
    BUSPortsChanged();                                                              // One of theirs may have been on
    fastIsConfigured = folderIsConfigured = false;
    if (folderPage != 0) CPUSetPages(folderPage,1,NULL,NULL);
    folderPage = 0;FOLReset(FOLIsWanted());
    CPUSetPages(0x20,0x80,NULL,NULL);
    CPUSetPages(0xE0,8,(bus.isCD && amiga.extra != NULL) ? amiga.extra : amiga.rom,NULL);
    CPUSetPages(0xC0,AMI_OLD_SLOW >> 16,bus.isOld ? amiga.slow : NULL,bus.isOld ? amiga.slow : NULL);
    AMISetOverlay(true);
}

/**
 * @brief      Take the memory it needs, all of it. It has no ROM until AMISetROM().
 */
bool AMIInitialise(void) {
    static const CPUMACHINE machine = { _Read,_Write,_ResetDevices,NULL };
    if (bus.chip == NULL) {
        bus.chip = _Allocate(BUS_CHIP_SIZE);amiga.rom = _Allocate(AMI_ROM_SIZE);
        if (bus.chip == NULL || amiga.rom == NULL || !CPUInitialise(&machine,bus.chip,BUS_CHIP_SIZE)) return false;
    }
    CPUSetPages(0xF8,8,amiga.rom,NULL);CPUSetPages(0xE0,8,amiga.rom,NULL);
    cia1.inA = _ReadA;cia1.inB = _ReadAB;cia1.changed = _ChangedA;cia1.setInterrupt = _SetInterruptA;
    cia1.serialMode = KEYHandshake;
    cia2.inA = _ReadB;cia2.inB = _ReadBB;cia2.changed = _ChangedB;cia2.setInterrupt = _SetInterruptB;
    if (!ALCInitialise()) return false;
    AMIReset(true);
    return true;
}

/**
 * @brief      Reset. A cold one clears the RAM, as if it had been off.
 */
void AMIReset(bool isCold) {
    if (isCold) {
        memset(bus.chip,0,BUS_CHIP_SIZE);
        if (wantedFast != amiga.fastSize) {
            free(amiga.fast);amiga.fast = NULL;amiga.fastSize = 0;
            if (wantedFast != 0 && (amiga.fast = _Allocate(wantedFast)) != NULL) amiga.fastSize = wantedFast;
        }
        if (amiga.fast != NULL) memset(amiga.fast,0,amiga.fastSize);
        bus.isNTSC = bus.isSixty = wantsNTSC;bus.clock = wantsNTSC ? BUS_NTSC_CLOCK : BUS_PAL_CLOCK;bus.length = 227;
        bus.isCD = wantedModel == 32;
        if (!bus.isCD && amiga.extra != NULL) { CPUSetPages(0xE0,8,amiga.rom,NULL);free(amiga.extra);amiga.extra = NULL; }
        bus.isOld = wantedModel == 500;amiga.chipSize = bus.isOld ? wantedChip : BUS_CHIP_SIZE;
        bus.isBigAgnus = bus.isOld && amiga.chipSize > AMI_OLD_CHIP;
        bus.high = (amiga.chipSize - 1) >> 16;bus.mask = amiga.chipSize - 2;
        if (bus.isOld && amiga.slow == NULL) amiga.slow = _Allocate(AMI_OLD_SLOW);  // (NULL : it does without)
        if (!bus.isOld) { free(amiga.slow);amiga.slow = NULL; }
        if (amiga.slow != NULL) memset(amiga.slow,0,AMI_OLD_SLOW);
        CPUSetModel(bus.isOld,amiga.chipSize);
    }
    _ResetDevices();
    CPUReset();
    BUSSetCosts();
}
