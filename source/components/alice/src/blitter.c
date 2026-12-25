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

#define ADDRESS(x)          ((x) & bus.mask)
typedef uint16_t __attribute__((may_alias)) WORD16;
#define CHIP(a)             (*(WORD16 *)(bus.chip + ADDRESS(a)))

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
 * @brief      An area. What it writes is a word behind what it reads, so memory can be moved on to itself. This is made
 *             into a loop for each usual job, by its constant arguments ; the last is for all the rest.
 */
static inline __attribute__((always_inline)) uint32_t _Area(int width,int height,const uint32_t use,const uint32_t f,const bool isDown,const bool isFill,const bool isShifted) {
    const int step = isDown ? -2 : 2;
    const int shiftA = isShifted ? (isDown ? 16 - (alice.blit.con0 >> 12) : alice.blit.con0 >> 12) : 0;
    const int shiftB = isShifted ? (isDown ? 16 - (alice.blit.con1 >> 12) : alice.blit.con1 >> 12) : 0;
    const int modA = isDown ? -alice.blit.modA : alice.blit.modA,modB = isDown ? -alice.blit.modB : alice.blit.modB;
    const int modC = isDown ? -alice.blit.modC : alice.blit.modC,modD = isDown ? -alice.blit.modD : alice.blit.modD;
    const uint32_t con1 = alice.blit.con1,first = alice.blit.firstMask,last = alice.blit.lastMask;
    uint8_t *const chip = bus.chip;
    uint32_t a = alice.blit.a,b = alice.blit.b,c = alice.blit.c,oldA = 0,oldB = 0,inB = alice.blit.bShifted,any = 0,d = 0;
    uint32_t pa = alice.blit.pointA,pb = alice.blit.pointB,pc = alice.blit.pointC,pd = alice.blit.pointD,to = 0;
    #define WORD(p)     (*(WORD16 *)(chip + ((p) & bus.mask)))
    bool isWaiting = false;                                                         // d is still to be written, at to
    for (int y = height;y > 0;y--) {
        uint32_t carry = (con1 & FILL_CARRY) ? 1 : 0,mask = first;
        for (int x = width;x > 0;x--) {
            if (x == 1) mask &= last;
            if (use & USE_A) { a = WORD(pa);pa += step; }
            const uint32_t masked = a & mask;
            uint32_t inA = masked;
            mask = 0xFFFF;
            if (isShifted) {
                inA = (isDown ? ((masked << 16) | oldA) >> shiftA : ((oldA << 16) | masked) >> shiftA) & 0xFFFF;
                oldA = masked;
            }
            if (use & USE_B) {
                b = WORD(pb);pb += step;
                inB = b;
                if (isShifted) { inB = (isDown ? ((b << 16) | oldB) >> shiftB : ((oldB << 16) | b) >> shiftB) & 0xFFFF;oldB = b; }
            }
            if (use & USE_C) { c = WORD(pc);pc += step; }
            if ((use & USE_D) && isWaiting) WORD(to) = d;
            d = _Logic(f,inA,inB,c) & 0xFFFF;
            if (isFill) d = _Fill(d,(con1 & FILL_XOR) != 0,&carry);
            any |= d;
            if (use & USE_D) { to = pd;pd += step;isWaiting = true; }
        }
        if (use & USE_A) pa += modA;
        if (use & USE_B) pb += modB;
        if (use & USE_C) pc += modC;
        if (use & USE_D) pd += modD;
    }
    if ((use & USE_D) && isWaiting) WORD(to) = d;
    if (use & USE_A) { alice.blit.a = a;alice.blit.pointA = ADDRESS(pa); }
    if (use & USE_B) { alice.blit.b = b;alice.blit.bShifted = inB;alice.blit.pointB = ADDRESS(pb); }
    if (use & USE_C) { alice.blit.c = c;alice.blit.pointC = ADDRESS(pc); }
    if (use & USE_D) alice.blit.pointD = ADDRESS(pd);
    return any;
}

//
//      Set memory to the same word : D only, with nothing that changes along the row.
//
static uint32_t KEEPINRAM(_Set)(int width,int height,uint32_t d) {
    uint32_t to = alice.blit.pointD;
    const uint32_t two = d | (d << 16);
    for (int y = height;y > 0;y--) {
        WORD16 *p = &CHIP(to);
        int n = width;
        if ((uintptr_t)p & 2) { *p++ = d;n--; }
        uint32_t __attribute__((may_alias)) *q = (void *)p;
        for (;n >= 8;n -= 8,q += 4) { q[0] = two;q[1] = two;q[2] = two;q[3] = two; }
        for (;n >= 2;n -= 2) *q++ = two;
        if (n) *(WORD16 *)q = d;
        to += width * 2 + alice.blit.modD;
    }
    alice.blit.pointD = ADDRESS(to);
    return d;
}

static bool _FitsUp(uint32_t p,int width,int height,int mod) {                      // It doesn't go round the end of memory
    const int64_t from = ADDRESS(p),to = from + (int64_t)(width * 2 + mod) * height;
    return from + width * 2 <= (int)bus.mask + 2 && to >= 0 && to + width * 2 <= (int)bus.mask + 2;
}

/**
 * @brief      Do an area now, whichever way is quickest.
 */
void KEEPINRAM(ALCBlitArea)(int width,int height) {
    const uint32_t con0 = alice.blit.con0,con1 = alice.blit.con1,f = con0 & 0xFF,use = con0 & 0x0F00;
    const bool isDown = (con1 & DESCENDING) != 0,isFill = (con1 & (FILL_OR | FILL_XOR)) != 0;
    const bool isWhole = (alice.blit.firstMask & alice.blit.lastMask) == 0xFFFF;
    const bool isShifted = (con0 >> 12) != 0 || ((con1 >> 12) != 0 && (use & USE_B)) || isDown;
    uint32_t any;
    #define DO(u,g)     (isDown ? _Area(width,height,u,g,true,false,true) : isShifted ? _Area(width,height,u,g,false,false,true) : _Area(width,height,u,g,false,false,false))
    if (isFill) any = _Area(width,height,use,f,isDown,true,true);
    else if (use == USE_D && !isDown && (f == 0 || f == 0xFF || (isWhole && (con0 >> 12) == 0)) && _FitsUp(alice.blit.pointD,width,height,alice.blit.modD)) {
        any = _Set(width,height,_Logic(f,alice.blit.a,alice.blit.bShifted,alice.blit.c) & 0xFFFF);
    } else switch (use | f) {
        case USE_A | USE_D | 0xF0:                  any = DO(USE_A | USE_D,0xF0);break; // Copy
        case USE_A | USE_B | USE_C | USE_D | 0xCA:  any = DO(0x0F00,0xCA);break;    // B where A is, else C : a cookie cut
        case USE_A | USE_B | USE_C | USE_D | 0xE2:  any = DO(0x0F00,0xE2);break;    // (and the other way)
        case USE_B | USE_C | USE_D | 0xCA:          any = DO(0x0700,0xCA);break;    // With A only the masks : a copy to any bit
        case USE_A | USE_C | USE_D | 0xCA:          any = DO(0x0B00,0xCA);break;    // Draw a shape in one colour
        case USE_A | USE_C | USE_D | 0x0A:          any = DO(0x0B00,0x0A);break;    // Cut its hole
        case USE_A | USE_C | USE_D | 0xFA:          any = DO(0x0B00,0xFA);break;    // Or it in
        case USE_A | USE_B | USE_D | 0xFC:          any = DO(0x0D00,0xFC);break;
        default:
            switch (use) {
                case USE_D:                 any = DO(USE_D,f);break;
                case USE_A | USE_D:         any = DO(USE_A | USE_D,f);break;
                case USE_A | USE_C | USE_D: any = DO(0x0B00,f);break;
                case 0x0F00:                any = DO(0x0F00,f);break;
                default:                    any = _Area(width,height,use,f,isDown,false,true);break;
            }
    }
    alice.blit.zero = any == 0;
}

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

/**
 * @brief      How long it takes, as it has only the clocks that the picture, sprites and memory's refresh leave it.
 */
static int64_t _TimeFor(int clocks) {
    const int lost = ALCTakenClocks(),free = BUS_LINE - 4 - lost;                   // In a line of the picture
    int line = alice.line,beam = BUSBeam();
    int64_t time = 0;
    while (clocks > 0) {
        const bool isPicture = line >= alice.windowTop && line < alice.windowBottom;
        const int all = isPicture ? free : BUS_LINE - 4,here = all * (BUS_LINE - beam) / BUS_LINE;
        if (here >= clocks) { time += (int64_t)clocks * BUS_LINE / all;break; }
        clocks -= here;time += BUS_LINE - beam;
        beam = 0;
        if (++line >= alice.lines) line = 0;
    }
    return time;
}

/**
 * @brief      Do it, and be busy for as long as it takes.
 */
static void KEEPINRAM(_Do)(void) {
    static const uint8_t clocks[16] = { 2,2,2,3,3,3,3,4,2,2,2,3,3,3,3,4 };          // For a word, by the channels in use
    const int width = alice.blit.width,height = alice.blit.lines;
    int each = clocks[(alice.blit.con0 >> 8) & 15];
    alice.blit.isWaiting = false;
    alice.blit.bOld = 0;                                                            // (What is shifted in with the next word)
    if (alice.blit.con1 & LINE_MODE) { ALCBlitLine(height);each = 4; }
    else {
        if ((alice.blit.con1 & (FILL_OR | FILL_XOR)) && !(alice.blit.con0 & USE_C)) each++; // (Filling takes one more, unless C has it.)
        ALCBlitArea(width,height);
    }
    int all = each * ((alice.blit.con1 & LINE_MODE) ? height : width * height);
    static const uint8_t isFull[16] = { 0,0,0,0,1,1,1,1,0,1,1,1,1,1,1,1 };          // It leaves the CPU nothing, so when they share
    if (!(alice.dmacon & DMA_BLITTERFIRST) && !(alice.blit.con1 & LINE_MODE) && isFull[(alice.blit.con0 >> 8) & 15]) all += all / 4; // it takes longer
    BUSSchedule(EVENT_BLITTER,BUSTime() + 3 + _TimeFor(all));
    BUSSetCosts();
}

static void _Start(int width,int height) {
    if (alice.blit.busy && !alice.blit.isWaiting) ALCBlitterEvent();                // (Started while busy : the last one ends.)
    alice.blit.width = width;alice.blit.lines = height;
    alice.blit.busy = alice.blit.isWaiting = alice.blit.zero = true;
    ALCBlitterCanRun();
}

/**
 * @brief      Its DMA may have been turned on, or it has been started : one that is waiting can be done.
 */
void ALCBlitterCanRun(void) { if (alice.blit.isWaiting && ALCDMA(DMA_BLITTER)) _Do(); }

void ALCBlitterEvent(void) {
    BUSSchedule(EVENT_BLITTER,BUS_NEVER);
    if (!alice.blit.busy || alice.blit.isWaiting) return;
    alice.blit.busy = false;
    BUSSetCosts();
    PAUSetRequest(INT_BLIT);
    if (alice.copper == COPPER_BLITTER) ALCCopperLine();
}

static uint32_t _High(uint32_t p,uint16_t d) { return (p & 0xFFFF) | ((d & bus.high) << 16); }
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
            alice.blit.bShifted = (alice.blit.con1 & DESCENDING) ? (((uint32_t)d << 16) | alice.blit.bOld) >> (16 - shift)
                                                                 : (((uint32_t)alice.blit.bOld << 16) | d) >> shift;
            alice.blit.b = alice.blit.bOld = d;
            break;
        }
        case 0x74:  alice.blit.a = d;break;
    }
}
