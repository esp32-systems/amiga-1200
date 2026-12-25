// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      blitter.c
//      Purpose :   The blitter.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A blit is all done when it is started, and is then busy for as long as a real one. (A program can't tell, unless it
//      changes what is being read before it has been.)
//

#include "alice_module.h"
#include "paula_module.h"

#define USE_A               (0x0800)
#define USE_B               (0x0400)
#define USE_C               (0x0200)
#define USE_D               (0x0100)
#define DESCENDING          (0x0002)                                                // BLTCON1
#define FILL_CARRY          (0x0004)
#define FILL_OR             (0x0008)
#define FILL_XOR            (0x0010)
#define LINE_MODE           (0x0001)

#define ADDRESS(x)          ((x) & (AMI_CHIP_SIZE - 2))
typedef uint16_t __attribute__((may_alias)) WORD16;
#define CHIP(a)             (*(WORD16 *)(amiga.chip + ADDRESS(a)))

/**
 * @brief      The logic function : bit n of it is the answer when A, B and C are n's bits.
 */
static inline __attribute__((always_inline)) uint32_t _Logic(uint32_t f,uint32_t a,uint32_t b,uint32_t c) {
    #define M(n) (-((f >> (n)) & 1))
    const uint32_t bc1 = (b & ((c & M(7)) | (~c & M(6)))) | (~b & ((c & M(5)) | (~c & M(4))));
    const uint32_t bc0 = (b & ((c & M(3)) | (~c & M(2)))) | (~b & ((c & M(1)) | (~c & M(0))));
    return (a & bc1) | (~a & bc0);
}

//
//      Fill a word from its right : each 1 turns the fill on or off. Exclusive leaves out the edge on the left.
//
static inline uint32_t _Fill(uint32_t d,bool isXor,uint32_t *carry) {
    uint32_t x = d ^ *carry;                                                        // Every bit is the xor of those to its right,
    x ^= x << 1;x ^= x << 2;x ^= x << 4;x ^= x << 8;                                // and itself.
    x &= 0xFFFF;
    *carry = x >> 15;
    return isXor ? x : (x | d);
}

/**
 * @brief      The plain way, for any : a word at a time, straight from the manual.
 */
static uint32_t KEEPINRAM(_Plain)(int width,int height) {
    const uint32_t con0 = alice.blit.con0,con1 = alice.blit.con1,f = con0 & 0xFF;
    const bool isDown = (con1 & DESCENDING) != 0,isFill = (con1 & (FILL_OR | FILL_XOR)) != 0;
    const int step = isDown ? -2 : 2,shiftA = con0 >> 12,shiftB = con1 >> 12;
    uint32_t a = alice.blit.a,b = alice.blit.b,c = alice.blit.c,oldA = 0,oldB = 0,any = 0;
    uint32_t pa = alice.blit.pointA,pb = alice.blit.pointB,pc = alice.blit.pointC,pd = alice.blit.pointD;
    for (int y = 0;y < height;y++) {
        uint32_t carry = (con1 & FILL_CARRY) ? 1 : 0;
        for (int x = 0;x < width;x++) {
            if (con0 & USE_A) { a = CHIP(pa);pa += step; }
            uint32_t masked = a;
            if (x == 0) masked &= alice.blit.firstMask;
            if (x == width - 1) masked &= alice.blit.lastMask;
            const uint32_t inA = isDown ? (((masked << 16) | oldA) >> (16 - shiftA)) & 0xFFFF : (((oldA << 16) | masked) >> shiftA) & 0xFFFF;
            oldA = masked;
            uint32_t inB = alice.blit.bShifted;
            if (con0 & USE_B) {
                b = CHIP(pb);pb += step;
                inB = isDown ? (((b << 16) | oldB) >> (16 - shiftB)) & 0xFFFF : (((oldB << 16) | b) >> shiftB) & 0xFFFF;
                oldB = b;
                alice.blit.bShifted = inB;
            }
            if (con0 & USE_C) { c = CHIP(pc);pc += step; }
            uint32_t d = _Logic(f,inA,inB,c) & 0xFFFF;
            if (isFill) d = _Fill(d,(con1 & FILL_XOR) != 0,&carry);
            any |= d;
            if (con0 & USE_D) { CHIP(pd) = d;pd += step; }
        }
        if (isDown) { pa -= alice.blit.modA;pb -= alice.blit.modB;pc -= alice.blit.modC;pd -= alice.blit.modD; }
        else { pa += alice.blit.modA;pb += alice.blit.modB;pc += alice.blit.modC;pd += alice.blit.modD; }
    }
    if (con0 & USE_A) { alice.blit.a = a;alice.blit.pointA = ADDRESS(pa); }
    if (con0 & USE_B) { alice.blit.b = b;alice.blit.pointB = ADDRESS(pb); }
    if (con0 & USE_C) { alice.blit.c = c;alice.blit.pointC = ADDRESS(pc); }
    if (con0 & USE_D) alice.blit.pointD = ADDRESS(pd);
    return any;
}

void ALCBlitArea(int width,int height) { alice.blit.zero = _Plain(width,height) == 0; }

/**
 * @brief      A line, a pixel at a time. A's pointer is the error, and its modulos what is added to that.
 */
void ALCBlitLine(int length) {
    const uint32_t con0 = alice.blit.con0,con1 = alice.blit.con1,f = con0 & 0xFF;
    int shift = con0 >> 12,texture = con1 >> 12;
    int16_t error = alice.blit.pointA;
    bool isNegative = (con1 & 0x40) != 0,isDrawn = false;
    uint32_t pc = alice.blit.pointC,pd = alice.blit.pointD,any = 0;
    for (int i = 0;i < length;i++) {
        uint32_t a = ((alice.blit.a & alice.blit.firstMask) >> shift) & 0xFFFF;
        if ((con1 & 2) && isDrawn) a = 0;                                           // Only one in each row, for filling
        const uint32_t b = ((alice.blit.b >> texture) & 1) ? 0xFFFF : 0;
        if (con0 & USE_C) alice.blit.c = CHIP(pc);
        const uint32_t d = _Logic(f,a,b,alice.blit.c) & 0xFFFF;
        isDrawn = true;
        texture = (texture - 1) & 15;
        int dx = 0,dy = 0;
        if (con1 & 0x10) {                                                          // Mostly across
            dx = (con1 & 4) ? -1 : 1;
            if (!isNegative) dy = (con1 & 8) ? -1 : 1;
        } else {
            dy = (con1 & 4) ? -1 : 1;
            if (!isNegative) dx = (con1 & 8) ? -1 : 1;
        }
        if (con0 & USE_A) error += isNegative ? alice.blit.modB : alice.blit.modA;
        isNegative = error < 0;
        if (con0 & USE_C) {
            if (dx > 0 && ++shift == 16) { shift = 0;pc += 2; }
            if (dx < 0 && --shift < 0) { shift = 15;pc -= 2; }
            if (dy != 0) pc += dy * alice.blit.modC;
        }
        if (dy != 0) isDrawn = false;
        any |= d;
        if (con0 & USE_D) CHIP(pd) = d;
        pd = pc;                                                                    // (Only the first is where D says.)
    }
    alice.blit.pointA = (alice.blit.pointA & 0xFFFF0000) | (uint16_t)error;
    alice.blit.pointC = ADDRESS(pc);alice.blit.pointD = ADDRESS(pd);
    alice.blit.con0 = (con0 & 0x0FFF) | (shift << 12);
    alice.blit.con1 = (con1 & 0x0FBF) | (texture << 12) | (isNegative ? 0x40 : 0);
    alice.blit.zero = any == 0;
}

static void _Start(int width,int height) {
    static const uint8_t clocks[16] = { 2,2,2,3,3,3,3,4,2,2,2,3,3,3,3,4 };          // For a word, by the channels in use
    if (alice.blit.busy) ALCBlitterEvent();                                         // (Started while busy : the last one ends.)
    int time;
    if (alice.blit.con1 & LINE_MODE) { ALCBlitLine(height);time = height * 4; }
    else { ALCBlitArea(width,height);time = width * height * clocks[(alice.blit.con0 >> 8) & 15]; }
    alice.blit.busy = true;
    AMISchedule(EVENT_BLITTER,ALCDMA(DMA_BLITTER) ? AMITime() + time + 4 : AMITime() + time + 4);
}

void ALCBlitterEvent(void) {
    AMISchedule(EVENT_BLITTER,AMI_NEVER);
    if (!alice.blit.busy) return;
    alice.blit.busy = false;
    PAUSetRequest(INT_BLIT);
    if (alice.copper == COPPER_BLITTER) ALCCopperLine();
}

static uint32_t _High(uint32_t p,uint16_t d) { return (p & 0xFFFF) | ((d & 0x1F) << 16); }
static uint32_t _Low(uint32_t p,uint16_t d) { return (p & 0xFFFF0000) | (d & 0xFFFE); }

void ALCBlitterWrite(int reg,uint16_t d) {
    switch (reg) {
        case 0x40:  alice.blit.con0 = d;break;
        case 0x42:  alice.blit.con1 = d;break;
        case 0x44:  alice.blit.firstMask = d;break;
        case 0x46:  alice.blit.lastMask = d;break;
        case 0x48:  alice.blit.pointC = _High(alice.blit.pointC,d);break;
        case 0x4A:  alice.blit.pointC = _Low(alice.blit.pointC,d);break;
        case 0x4C:  alice.blit.pointB = _High(alice.blit.pointB,d);break;
        case 0x4E:  alice.blit.pointB = _Low(alice.blit.pointB,d);break;
        case 0x50:  alice.blit.pointA = _High(alice.blit.pointA,d);break;
        case 0x52:  alice.blit.pointA = (alice.blit.pointA & 0xFFFF0000) | d;break; // (It is a line's error too.)
        case 0x54:  alice.blit.pointD = _High(alice.blit.pointD,d);break;
        case 0x56:  alice.blit.pointD = _Low(alice.blit.pointD,d);break;
        case 0x58: {                                                                // BLTSIZE : off it goes
            const int w = d & 0x3F,h = d >> 6;
            _Start((w == 0) ? 64 : w,(h == 0) ? 1024 : h);
            break;
        }
        case 0x5A:  alice.blit.con0 = (alice.blit.con0 & 0xFF00) | (d & 0xFF);break;
        case 0x5C:  alice.blit.height = d & 0x7FFF;break;
        case 0x5E: {
            const int w = d & 0x7FF;
            _Start((w == 0) ? 2048 : w,(alice.blit.height == 0) ? 32768 : alice.blit.height);
            break;
        }
        case 0x60:  alice.blit.modC = d & 0xFFFE;break;
        case 0x62:  alice.blit.modB = d & 0xFFFE;break;
        case 0x64:  alice.blit.modA = d & 0xFFFE;break;
        case 0x66:  alice.blit.modD = d & 0xFFFE;break;
        case 0x70:  alice.blit.c = d;break;
        case 0x72: {                                                                // It is shifted as it is written
            const int shift = alice.blit.con1 >> 12;
            alice.blit.bShifted = (alice.blit.con1 & DESCENDING) ? (((uint32_t)d << 16) | alice.blit.b) >> (16 - shift)
                                                                 : (((uint32_t)alice.blit.b << 16) | d) >> shift;
            alice.blit.b = d;
            break;
        }
        case 0x74:  alice.blit.a = d;break;
    }
}
