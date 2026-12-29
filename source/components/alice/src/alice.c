// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      alice.c
//      Purpose :   The beam, the registers, and what is fetched for each line.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#include <string.h>
#include "alice_module.h"
#include "lisa_module.h"
#include "paula_module.h"
#include "floppy_module.h"

ALICE alice;

#define FIRST_FETCH         (0x18)                                                  // Nothing is fetched outside these
#define LAST_FETCH          (0xD8)
#define SPRITE_FETCH        (0x15)                                                  // Sprite 0's first
#define BLANK_END           (bus.isSixty ? 20 : 25)                                 // The sprites' first line

// *******************************************************************************************
//
//                                      Bitplanes
//
//      The fetch comes in units : so many colour clocks, each getting so many words for each plane.
//
// *******************************************************************************************

static struct {
    bool begun,ended;                                                               // In this line
    int next,stop;                                                                  // Where the next unit is, and where they end
    int block;                                                                      // The block of it Lisa is being given, or -1
    int units;                                                                      // and how many units are in it
} fetch;

#define CONTROL_DELAY       (4)                                                     // From a write to BPLCON0 to the first access that it changes, in low resolution
#define LATE_START          (3)                                                     // Planes that come on this soon after a fetch starts are in all of it

static int _Planes(void) {
    const int n = (alice.bplcon0 >> 12) & 7;
    return (alice.bplcon0 & 0x10) ? 8 : n;
}
static int _Resolution(void) { return (alice.bplcon0 & 0x40) ? 2 : (alice.bplcon0 & 0x8000) ? 1 : 0; } // 0 low, 1 high, 2 super
static int _FetchWords(void) { static const int words[4] = { 1,2,2,4 };return words[alice.fmode & 3]; } // For each access

//
//      A unit's length, and an access's : a plane's access is 1, 2 or 4 words, and lasts 8, 4 or 2 clocks a word. At least 8 clocks are
//      done at once, so there can be several accesses in it.
//
static int _UnitClocks(void) {
    const int clocks = (8 >> _Resolution()) * _FetchWords();
    return (clocks < 8) ? 8 : clocks;
}
static int _AccessClocks(void) { return (8 >> _Resolution()) * _FetchWords(); }

//
//      Each plane has its own clock in the first 8 of an access (or in all of a shorter one). Plane 1 is the last, and it is when
//      that comes that they are all shown.
//
static int _Slots(void) { const int clocks = _AccessClocks();return (clocks < 8) ? clocks : 8; }
static int _Slot(int plane,int slots) {
    static const int eight[8] = { 7,3,5,1,6,2,4,0 },four[8] = { 3,1,2,0,8,8,8,8 },two[8] = { 1,0,8,8,8,8,8,8 };
    return (slots == 8) ? eight[plane] : (slots == 4) ? four[plane] : two[plane];
}

/**
 * @brief      Add a modulo to a plane's pointer. In the wide modes the part of it that is less than an access doesn't count,
 *             so 122 is 120 when 8 bytes are fetched at a time. (Deluxe Galaga)
 */
static inline uint32_t _AddModulo(uint32_t pointer,int modulo) {
    return pointer + ((alice.fmode & 3) ? (modulo & ~(_FetchWords() * 2 - 1)) : modulo);
}

/**
 * @brief      Fetch what would have been, up to a place in the line. It is called before anything that changes it. One that
 *             is only partly done isn't counted, as plane 1 is the last, and that is when they are all shown.
 */
static void KEEPINRAM(_FetchSome)(int beam,int planes) {
    if (fetch.ended) return;
    if (!alice.inWindow) return;
    const int unit = _UnitClocks();
    if (!fetch.begun) {
        const int start = (alice.ddfStart < FIRST_FETCH) ? FIRST_FETCH : alice.ddfStart;
        const int stop = (alice.ddfStop > LAST_FETCH) ? LAST_FETCH : alice.ddfStop;
        if (beam <= start) return;
        if (stop < start || !ALCDMA(DMA_BITPLANES)) { fetch.ended = true;return; }  // (It has to be on when it would start.)
        fetch.begun = true;fetch.next = start;fetch.block = -1;fetch.units = 0;
        fetch.stop = start + ((stop - start + unit - 1) / unit + 1) * unit;         // It goes on for one more
        //
        //      Stopping half way through one of 32 clocks doesn't. Deluxe Galaga's picture shows it, as 38 to C8 has to be 40 bytes
        //      in FMODE 3. FS-UAE does fetch one more, and that picture is garbled there. 38 to D0 does go on for one more.
        //
        if (unit == 32 && (stop - start) % unit == unit / 2) fetch.stop -= unit;
    }
    const int access = _AccessClocks(),slots = _Slots();
    int units = 0;
    for (int at = fetch.next;at < fetch.stop && at + slots <= beam;at += access) units++;
    if (units > 0 && planes > 0 && ALCDMA(DMA_BITPLANES)) {                         // (If not, the time still goes by.)
        const int bytes = _FetchWords() * 2 * units;
        int spare;
        uint8_t *to = LSAAddFetch(&fetch.block,fetch.next,_Resolution(),alice.fmode & 3,planes,bytes,&spare);
        for (int p = 0;p < planes;p++) {
            uint32_t from = alice.planePointer[p] & bus.mask;
            alice.planePointer[p] = from + bytes;
            if (to == NULL) continue;                                               // (Too much in the line : Lisa has no room.)
            if (from + bytes <= bus.mask + 2) memcpy(to + p * spare,bus.chip + from,bytes);
            else for (int i = 0;i < bytes;i += 2) *(uint16_t *)(to + p * spare + i) = BUSChip16(from + i);
        }
    }
    fetch.next += units * access;
    if (fetch.next >= fetch.stop) {
        fetch.ended = true;
        if (alice.fmode & 0x4000) {                                                 // Lines shown twice : the first modulo goes back,
            const int which = (alice.line ^ (alice.diwStart >> 8)) & 1;             // the second on
            for (int p = 0;p < planes;p++) alice.planePointer[p] = _AddModulo(alice.planePointer[p],alice.modulo[which]);
        } else for (int p = 0;p < planes;p++) alice.planePointer[p] = _AddModulo(alice.planePointer[p],alice.modulo[p & 1]);
    }
}

/**
 * @brief      The clocks that a line of the picture, and its sprites, take from everything else.
 */
int ALCTakenClocks(void) {
    int taken = ALCDMA(DMA_SPRITES) ? 16 : 0;
    if (ALCDMA(DMA_BITPLANES) && alice.ddfStop >= alice.ddfStart) taken += (alice.ddfStop - alice.ddfStart + 8) * _Planes() / _AccessClocks();
    return (taken > 200) ? 200 : taken;
}

static void KEEPINRAM(_FetchTo)(int beam) { _FetchSome(beam,_Planes()); }

/**
 * @brief      BPLCON0. The access that it comes in the middle of has the old planes in the clocks before it, and the new in
 *             those after. One that doesn't come keeps what it had. If plane 1 doesn't, or there are none now, then nothing
 *             is shown.
 */
static void KEEPINRAM(_SetControl)(uint16_t d,int beam) {
    const int at = beam + (CONTROL_DELAY >> _Resolution()),before = _Planes();
    if (before == 0 && !fetch.begun && !fetch.ended && beam <= ((alice.ddfStart < FIRST_FETCH) ? FIRST_FETCH : alice.ddfStart) + LATE_START) { alice.bplcon0 = d;return; }
    _FetchTo(at - 1);
    const bool isSame = ((alice.bplcon0 ^ d) & 0x8040) == 0;                        // The resolution
    alice.bplcon0 = d;
    const int after = _Planes(),slots = _Slots();
    if (!isSame || before == after || fetch.ended || !fetch.begun || at <= fetch.next || fetch.next >= fetch.stop || !ALCDMA(DMA_BITPLANES)) return;
    const int bytes = _FetchWords() * 2,most = (before > after) ? before : after;
    bool comes[8] = { false };
    int highest = 0;
    for (int p = 0;p < most;p++) {
        comes[p] = p < ((fetch.next + _Slot(p,slots) < at) ? before : after) && _Slot(p,slots) < slots;
        if (comes[p]) highest = p + 1;
    }
    if (comes[0] && after > 0) {
        int spare;
        fetch.block = -1;
        uint8_t *to = LSAAddFetch(&fetch.block,fetch.next,_Resolution(),alice.fmode & 3,highest,bytes,&spare);
        for (int p = 0;p < highest && to != NULL;p++) {
            const uint32_t from = alice.planePointer[p] - (comes[p] ? 0 : bytes);
            for (int i = 0;i < bytes;i += 2) *(uint16_t *)(to + p * spare + i) = BUSChip16((from + i) & bus.mask);
        }
        fetch.block = -1;
    }
    const bool isLast = fetch.next + _AccessClocks() >= fetch.stop;
    for (int p = 0;p < most;p++) if (comes[p]) {
        alice.planePointer[p] += bytes;
        if (isLast) alice.planePointer[p] = _AddModulo(alice.planePointer[p],alice.modulo[p & 1]);
    }
    fetch.next += _AccessClocks();
    if (isLast) fetch.ended = true;
}

// *******************************************************************************************
//
//                                          Sprites
//
//      Each has two accesses in a line : its position, or its picture.
//
// *******************************************************************************************

static uint32_t _SpriteLines(uint32_t position,uint32_t control,int *bottom) {
    *bottom = (control >> 8) | ((control & 2) << 7) | ((control & 0x20) << 4);
    return (position >> 8) | ((control & 4) << 6) | ((control & 0x40) << 3);
}

static void KEEPINRAM(_FetchSprites)(void) {
    if (alice.line < BLANK_END || !ALCDMA(DMA_SPRITES)) return;
    static const int widths[4] = { 1,2,2,4 };
    const int words = widths[(alice.fmode >> 2) & 3];
    for (int n = 0;n < 8;n++) {
        uint32_t p = alice.spritePointer[n];
        const int beam = SPRITE_FETCH + n * 4;
        if (alice.line == alice.sprite[n].bottom || alice.line == BLANK_END) {      // A new position
            const uint16_t position = BUSChip16(p),control = BUSChip16(p + words * 2);
            alice.spritePointer[n] = (p + words * 4) & bus.mask;
            alice.sprite[n].on = false;
            ALCWrite(0x140 + n * 8,position,beam);ALCWrite(0x142 + n * 8,control,beam);
            continue;
        }
        if (alice.line == alice.sprite[n].top) alice.sprite[n].on = true;
        if (!alice.sprite[n].on) continue;
        uint16_t a[4] = { 0,0,0,0 },b[4] = { 0,0,0,0 };
        for (int i = 0;i < words;i++) { a[i] = BUSChip16(p + i * 2);b[i] = BUSChip16(p + (words + i) * 2); }
        const bool isTwice = (alice.fmode & 0x8000) && alice.sprite[n].isTwice && !((alice.line ^ alice.sprite[n].top) & 1);
        if (!isTwice) alice.spritePointer[n] = (p + words * 4) & bus.mask;
        LSASprite(n,beam,a,b);
    }
}

// *******************************************************************************************
//
//                                      The beam
//
// *******************************************************************************************

//
//      Where the window's top and bottom are. The ninth bits are guessed, unless DIWHIGH was written after.
//
static void _Window(void) {
    alice.windowTop = alice.diwStart >> 8;
    alice.windowBottom = (alice.diwStop >> 8) | ((alice.diwStop & 0x8000) ? 0 : 0x100);
    if (alice.diwHighSet) {
        alice.windowTop = (alice.diwStart >> 8) | ((alice.diwHigh & 7) << 8);
        alice.windowBottom = (alice.diwStop >> 8) | (((alice.diwHigh >> 8) & 7) << 8);
    }
}

int ALCStartFrame(void) {
    if (alice.bplcon0 & 4) alice.isLong = !alice.isLong;                            // Interlaced : long and short in turn. Or as it was
    const bool wasSixty = bus.isSixty;
    bus.isSixty = alice.beamconSet ? !(alice.beamcon & 0x20) : bus.isNTSC;          // (PAL is a bit of BEAMCON0)
    if (bus.isSixty != wasSixty) LSARedraw();
    alice.lines = alice.isLong ? BUS_LINES : BUS_LINES - 1;
    alice.line = -1;alice.inWindow = false;
    ALCCopperJump(0);
    return alice.lines;
}

void KEEPINRAM(ALCStartLine)(void) {
    alice.line++;
    if (alice.line == alice.windowTop) alice.inWindow = true;
    if (alice.line == alice.windowBottom) alice.inWindow = false;
    fetch.begun = fetch.ended = false;fetch.next = 0;
    LSAStartLine(alice.line,alice.isLong);
    _FetchSprites();
    ALCCopperStartLine();
}

void KEEPINRAM(ALCEndLine)(void) {
    _FetchTo(BUS_LINE + 64);
    LSAEndLine();
}

// *******************************************************************************************
//
//                                      Registers
//
// *******************************************************************************************

static uint16_t _Set(uint16_t old,uint16_t d) { return (d & 0x8000) ? old | (d & 0x7FFF) : old & ~d; }

uint16_t KEEPINRAM(ALCRead)(int reg) {
    switch (reg) {
        case 0x002: return (alice.dmacon & 0x07FF) | (alice.blit.busy ? 0x4000 : 0) | (alice.blit.zero ? 0x2000 : 0);
        case 0x004: {                                                               // VPOSR : an A1200's Alice, or an A500's Agnus
            return (alice.isLong ? 0x8000 : 0) | (bus.isNTSC ? 0x1000 : 0) | ((!bus.isOld && bus.length != 227) ? 0x80 : 0) | (bus.isBigAgnus ? 0x2000 : bus.isOld ? 0 : 0x2300) | ((alice.line >> 8) & 7);
        }
        case 0x006: return ((alice.line & 0xFF) << 8) | BUSBeam();
        case 0x00A: return CTRReadPort(0);
        case 0x00C: return CTRReadPort(1);
        case 0x00E: return LSAReadCollisions();
        case 0x088: case 0x08A:                                                     // Reading these jumps too (Innocent Until Caught)
            ALCCopperJump((reg - 0x88) / 2);return 0xFFFF;
        case 0x07C: return bus.isOld ? 0xFFFF : 0x00F8;                             // Lisa. The first Denise hasn't it
        default:    if (reg >= 0x180 && reg < 0x1C0) return LSAReadColour((reg - 0x180) / 2);
                    return PAURead(reg);
    }
}

//
//      What an A500's chips haven't got. false : the register isn't there.
//
static bool _IsOld(int reg,uint16_t *d) {
    switch (reg) {
        case 0x05A: case 0x05C: case 0x05E: case 0x1DC: return bus.isBigAgnus;      // (Its big blits)
        case 0x106: case 0x10C: case 0x10E: case 0x1E4: case 0x1FC: return false;
        case 0x100: *d &= 0xFF0E;break;                                             // No eighth plane, or super high resolution
        case 0x102: *d &= 0x00FF;break;
        case 0x104: *d &= 0x007F;break;
    }
    return reg < 0x1C0;
}

void KEEPINRAM(ALCWrite)(int reg,uint16_t d,int beam) {
    if (reg >= 0x180 && reg < 0x1C0) { LSAWrite(reg,d,beam);return; }               // Colours, most often
    if (bus.isOld && !_IsOld(reg,&d)) return;
    if (reg >= 0x40 && reg < 0x76) { ALCBlitterWrite(reg,d);return; }
    if (reg == 0x07E || (reg >= 0x9A && reg < 0xE0)) { PAUWrite(reg,d);return; }    // DSKSYNC, INTENA, INTREQ, ADKCON and sound
    switch (reg) {
        case 0x02A: alice.isLong = (d & 0x8000) != 0;break;                         // VPOSW
        case 0x02E: alice.copperDanger = (d & 2) != 0;break;
        case 0x080: case 0x084: {
            uint32_t *p = &alice.copperList[(reg - 0x80) / 4];
            *p = (*p & 0xFFFF) | ((d & bus.high) << 16);
            break;
        }
        case 0x082: case 0x086: {
            uint32_t *p = &alice.copperList[(reg - 0x80) / 4];
            *p = (*p & 0xFFFF0000) | (d & 0xFFFE);
            break;
        }
        case 0x088: ALCCopperJump(0);break;
        case 0x08A: ALCCopperJump(1);break;
        case 0x08E: alice.diwStart = d;alice.diwHighSet = false;_Window();LSAWrite(reg,d,beam);break;
        case 0x090: alice.diwStop = d;alice.diwHighSet = false;_Window();LSAWrite(reg,d,beam);break;
        case 0x1E4: alice.diwHigh = d;alice.diwHighSet = true;_Window();LSAWrite(reg,d,beam);break;
        case 0x092: _FetchTo(beam);alice.ddfStart = d & 0xFC;break;
        case 0x094: _FetchTo(beam);alice.ddfStop = d & 0xFC;break;
        case 0x096: {
            _FetchTo(beam);
            const uint16_t was = alice.dmacon;
            alice.dmacon = _Set(was,d) & 0x07FF;
            if (was & ~alice.dmacon & (DMA_COPPER | DMA_MASTER)) LSAForgetAfter(beam); // (Starglider 2)
            if ((was ^ alice.dmacon) & (DMA_COPPER | DMA_MASTER)) { if (ALCCopperCanRun()) ALCCopperLine(); }
            ALCBlitterCanRun();
            PAUChangedDMA(was);
            break;
        }
        case 0x100: _SetControl(d,beam);LSAWrite(reg,d,beam);break;
        case 0x108: _FetchTo(beam);alice.modulo[0] = d & 0xFFFE;break;
        case 0x10A: _FetchTo(beam);alice.modulo[1] = d & 0xFFFE;break;
        case 0x1DC: alice.beamcon = d;alice.beamconSet = true;break;
        case 0x1FC: _FetchTo(beam);alice.fmode = d;LSAWrite(reg,d,beam);break;
        default:
            if (reg >= 0xE0 && reg < 0x100) {
                _FetchTo(beam);
                uint32_t *p = &alice.planePointer[(reg - 0xE0) / 4];
                *p = (reg & 2) ? (*p & 0xFFFF0000) | (d & 0xFFFE) : (*p & 0xFFFF) | ((d & bus.high) << 16);
            } else if (reg >= 0x120 && reg < 0x140) {
                uint32_t *p = &alice.spritePointer[(reg - 0x120) / 4];
                *p = (reg & 2) ? (*p & 0xFFFF0000) | (d & 0xFFFE) : (*p & 0xFFFF) | ((d & bus.high) << 16);
            } else if (reg >= 0x98 && reg < 0x180) {                                // Lisa's : planes' and sprites' registers
                if (reg >= 0x140) {
                    const int n = (reg - 0x140) / 8;
                    static uint16_t position[8],control[8];
                    if ((reg & 6) == 0) { position[n] = d;alice.sprite[n].isTwice = (d & 0x80) != 0; }
                    if ((reg & 6) == 2) control[n] = d;
                    if ((reg & 6) < 4) alice.sprite[n].top = _SpriteLines(position[n],control[n],&alice.sprite[n].bottom);
                }
                LSAWrite(reg,d,beam);
            } else if (reg < 0x40) PAUWrite(reg,d);
            break;
    }
}

void ALCReset(void) {
    memset(&alice,0,sizeof(alice));
    alice.line = 0;alice.lines = BUS_LINES;alice.isLong = true;
    alice.diwStop = 0;_Window();
    for (int i = 0;i < 8;i++) alice.sprite[i].top = alice.sprite[i].bottom = -1;
    BUSSchedule(EVENT_COPPER,BUS_NEVER);BUSSchedule(EVENT_BLITTER,BUS_NEVER);
    LSAReset();
}

bool ALCInitialise(void) { return LSAInitialise(); }
