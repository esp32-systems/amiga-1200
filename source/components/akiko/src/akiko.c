// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      akiko.c
//      Purpose :   Akiko : its identity, pixels to planes, and the memory that is kept.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      $B80000 $C0CACAFE. $30 the two wires of a 1K memory (24C08) that keeps what games save. $38 takes 32 pixels of a byte each,
//      as 8 longs, and then gives 8 longs, one for each bitplane. The rest is in drive.c.
//

#include <string.h>
#include "akiko_local.h"
#include "chipset_module.h"

#define KEPT_FILE           "/software/amiga-1200/cd32.sav"
#define KEPT_SIZE           (1024)
#define KEPT_PAGE           (16)                                                    // What is written at once stays in one of these
#define QUIET               (50)                                                    // Frames after the last write, before the file is

static uint32_t pixels[8],planes[8];
static int pixelsIn = 0,planesOut = 0;

// *******************************************************************************************
//
//                                  The memory that is kept
//
// *******************************************************************************************

static uint8_t kept[KEPT_SIZE];
static bool isLoaded = false;
static int unsaved = 0;
static struct { bool clock,data,out;                                                // out : what it puts on the data wire
                enum { WAITING,DEVICE,ADDRESS,TAKING,GIVING } doing;
                int bits,address;
                uint8_t shift;
                bool isAnswering,isRefused; } wires;
static uint16_t wiresWritten = 0;                                                   // 15 clock, 14 data, 7 and 6 that they are put out

static void _Load(void) {
    if (isLoaded) return;
    isLoaded = true;memset(kept,0xFF,sizeof(kept));
    const int32_t h = STGIsAvailable() ? FSOpenMode(KEPT_FILE,FSMODE_READ) : -1;
    if (h >= 0) { FSRead(h,kept,KEPT_SIZE);FSClose(h); }
}

static void _Save(void) {
    if (!STGIsAvailable()) return;
    FSCreateDirectory("/software"),FSCreateDirectory("/software/amiga-1200");
    const int32_t h = FSOpenMode(KEPT_FILE,FSMODE_WRITE | FSMODE_CREATE);
    if (h < 0 || FSWrite(h,kept,KEPT_SIZE) != KEPT_SIZE) LOG("Can't write " KEPT_FILE);
    if (h >= 0) FSClose(h);
}

static void _ByteDone(void) {                                                       // 8 bits have come
    switch (wires.doing) {
        case DEVICE:
            if ((wires.shift & 0xF0) != 0xA0) { wires.doing = WAITING;break; }
            wires.address = (wires.address & 0xFF) | ((wires.shift & 6) << 7);
            wires.isAnswering = true;wires.doing = (wires.shift & 1) ? GIVING : ADDRESS;break;
        case ADDRESS:
            wires.address = (wires.address & 0x300) | wires.shift;wires.isAnswering = true;wires.doing = TAKING;break;
        case TAKING:
            kept[wires.address] = wires.shift;unsaved = QUIET;
            wires.address = (wires.address & ~(KEPT_PAGE - 1)) | ((wires.address + 1) & (KEPT_PAGE - 1));
            wires.isAnswering = true;break;
        default:    break;
    }
}

static void _Wires(bool clock,bool data) {
    if (wires.clock && clock && data != wires.data) {                               // Data only changes with the clock on to start, or stop
        wires.doing = data ? WAITING : DEVICE;wires.bits = 0;wires.isAnswering = false;wires.out = true;
    } else if (clock && !wires.clock) {                                             // It is looked at as the clock goes on
        if (wires.doing == GIVING && !wires.isAnswering) { if (wires.bits == 8) wires.isRefused = data; }
        else if (!wires.isAnswering && wires.doing != WAITING && wires.bits < 8) wires.shift = (wires.shift << 1) | data;
        wires.bits++;
    } else if (!clock && wires.clock && wires.doing != WAITING) {                   // and changes as it goes off
        wires.out = true;
        if (wires.bits == 8 && (wires.doing != GIVING)) { _ByteDone();if (wires.isAnswering) wires.out = false; }
        else if (wires.bits == 8) { }                                               // The program answers
        else if (wires.bits >= 9) {
            wires.bits = 0;
            if (wires.doing == GIVING) {
                if (!wires.isAnswering && wires.isRefused) wires.doing = WAITING;
                else { wires.shift = kept[wires.address];wires.address = (wires.address + 1) & (KEPT_SIZE - 1); }
            }
            wires.isAnswering = false;
        } else if (wires.isAnswering) wires.out = false;
        if (wires.doing == GIVING && !wires.isAnswering && wires.bits < 8) wires.out = (wires.shift >> (7 - wires.bits)) & 1;
    }
    wires.clock = clock;wires.data = data;
}

static void _WriteWires(int reg,uint8_t d) {
    if (reg == 0x30) wiresWritten = (wiresWritten & 0x00FF) | (d << 8);
    if (reg == 0x32) wiresWritten = (wiresWritten & 0xFF00) | d;
    if (reg != 0x32) return;                                                        // (A long is written, so this is the last that matters)
    const bool clock = !(wiresWritten & 0x80) || (wiresWritten & 0x8000),data = !(wiresWritten & 0x40) || (wiresWritten & 0x4000);
    _Load();
    _Wires(clock,data);
}

static uint8_t _ReadWires(int reg) {
    if (reg == 0x32) return wiresWritten & 0xFF;
    if (reg != 0x30) return 0;
    const bool data = (!(wiresWritten & 0x40) || (wiresWritten & 0x4000)) && wires.out; // Either can pull it down
    return (wires.clock ? 0x80 : 0) | (data ? 0x40 : 0);
}

// *******************************************************************************************
//
//                                      Pixels to planes
//
// *******************************************************************************************

static void _Convert(void) {
    memset(planes,0,sizeof(planes));
    for (int i = 0;i < 32;i++) {
        const uint32_t pixel = pixels[i >> 2] >> ((3 - (i & 3)) * 8);
        for (int p = 0;p < 8;p++) planes[p] |= ((pixel >> p) & 1) << (31 - i);
    }
}

static uint8_t _ReadPlanes(int reg) {
    if (reg == 0x38) { if (planesOut == 0) _Convert();pixelsIn = 0; }
    const uint8_t d = planes[planesOut] >> ((3 - (reg & 3)) * 8);
    if (reg == 0x3B) planesOut = (planesOut + 1) & 7;
    return d;
}

static void _WritePixels(int reg,uint8_t d) {
    const int shift = (3 - (reg & 3)) * 8;
    pixels[pixelsIn] = (pixels[pixelsIn] & ~(0xFFu << shift)) | ((uint32_t)d << shift);
    planesOut = 0;
    if (reg == 0x3B) pixelsIn = (pixelsIn + 1) & 7;
}

// *******************************************************************************************
//
//                                          All of it
//
// *******************************************************************************************

static uint8_t _ReadByte(int reg) {
    static const uint8_t identity[4] = { 0xC0,0xCA,0xCA,0xFE };
    if (reg < 4) return identity[reg];
    if (reg < 0x30) return DRVRead(reg);
    if (reg < 0x34) return _ReadWires(reg);
    return (reg >= 0x38 && reg < 0x3C) ? _ReadPlanes(reg) : 0;
}

uint32_t AKIRead(uint32_t a,int size) {
    uint32_t d = 0;
    for (int i = 0;i < size;i++) d = (d << 8) | _ReadByte((a + i) & 0x3F);
    return d;
}

void AKIWrite(uint32_t a,uint32_t d,int size) {
    for (int i = 0;i < size;i++) {
        const int reg = (a + i) & 0x3F;
        const uint8_t v = d >> ((size - 1 - i) * 8);
        if (reg >= 0x38 && reg < 0x3C) _WritePixels(reg,v);
        else if (reg >= 0x30 && reg < 0x34) _WriteWires(reg,v);
        else if (reg < 0x30) DRVWrite(reg,v);
    }
}

void AKIUpdate(void) { if (unsaved != 0 && --unsaved == 0) _Save(); }

void AKIReset(void) {
    if (unsaved != 0) { unsaved = 0;_Save(); }
    memset(&wires,0,sizeof(wires));wires.clock = wires.data = wires.out = true;wiresWritten = 0;
    pixelsIn = planesOut = 0;
    DRVReset();
}
