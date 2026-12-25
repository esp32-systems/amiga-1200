// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      lisa.c
//      Purpose :   Each line, from what was fetched to the display.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#include <string.h>
#include <stdlib.h>
#include "lisa_module.h"
#include "display_module.h"
#include "chipset_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

typedef uint32_t __attribute__((may_alias)) WORD32;

// *******************************************************************************************
//
//                                      The records
//
// *******************************************************************************************

#define MAX_CHANGES         (184)                                                   // The copper can do 56 in a line, and the CPU 110
#define MAX_DATA            (1536 + 256)                                            // 8 planes, 1,280 across and more ; and sprites
#define REG_FETCH           (0x200)                                                 // Not a register : a block of bitplanes' data
#define REG_SPRITE          (0x208)                                                 // and of sprite n's

#ifdef RUNTIME
#define LINES               (4)
#else
#define LINES               (24)
#endif

typedef struct { uint16_t reg,beam;uint32_t value; } CHANGE;                        // value : where in data, for the last two
typedef struct { int16_t beam;uint8_t resolution,fetchMode,planes,spare;uint16_t stride,bytes; } BLOCK; // Before its data

typedef struct {
    int16_t line;
    bool isLong,isDrawn,isFirst;
    uint16_t changes,data;
    CHANGE change[MAX_CHANGES];
    uint8_t bytes[MAX_DATA];
} LINE;

static LINE lines[LINES];                                                           // Not allocated : 79K together is hard to find by then
static volatile uint32_t made = 0,done = 0;                                         // How many lines
static LINE *line;                                                                  // The one being made
static bool isDrawing = false,isFirst = false;
static volatile bool redraw = true;
static uint16_t colours[2][256];                                                    // Core 0's copy : high and low halves
static int colourBank = 0;
static bool isLow = false,readsColours = false;

static void _Draw(LINE *l);
#ifndef RUNTIME
static TaskHandle_t task = NULL;
static volatile bool isAsleep = false;
#define WAKE_AT             (4)                                                     // So many lines wait for it to be woken early

static inline void _Wake(void) { if (isAsleep) { isAsleep = false;xTaskNotifyGive(task); } }
#endif

void KEEPINRAM(LSAWait)(void) {
    #ifndef RUNTIME
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is Lisa asking : for the display.)
    if (done != made) _Wake();
    while (done != made) if (xPortGetCoreID() != 0) vTaskDelay(1);                  // (On core 0 it is never long : 24 lines at most.)
    #endif
}
bool LSAReady(void) { return made - done < 4; }

void LSAStartFrame(bool draw) { isDrawing = draw;isFirst = true; }

void KEEPINRAM(LSAStartLine)(int n,bool isLong) {
    #ifndef RUNTIME
    while (made - done >= LINES - 1) { }                                            // (Core 1 must have every change.)
    #endif
    line = &lines[made % LINES];
    line->line = n;line->isLong = isLong;line->isDrawn = isDrawing;line->isFirst = isFirst;
    line->changes = line->data = 0;
    isFirst = false;
}

void KEEPINRAM(LSAEndLine)(void) {
    #ifdef RUNTIME
    _Draw(line);
    made++;done++;
    #else
    __sync_synchronize();
    made++;
    if (made - done >= WAKE_AT) _Wake();
    #endif
}

//
//      In the order of where they are : the copper runs ahead, so one from the CPU may go before some of its.
//
static void KEEPINRAM(_Change)(int reg,uint32_t value,int beam) {
    if (line == NULL || line->changes >= MAX_CHANGES) return;
    CHANGE *c = &line->change[line->changes++];
    while (c != line->change && c[-1].beam > beam) { *c = c[-1];c--; }
    c->reg = reg;c->beam = beam;c->value = value;
}

/**
 * @brief      The copper has been stopped : it had run ahead, to the end of the line, and what it did after this never was.
 */
void LSAForgetAfter(int beam) {
    if (line == NULL) return;
    int kept = 0;
    for (int i = 0;i < line->changes;i++) if (line->change[i].beam <= beam || line->change[i].reg >= REG_FETCH) line->change[kept++] = line->change[i];
    line->changes = kept;
}

void KEEPINRAM(LSAWrite)(int reg,uint16_t d,int beam) {
    if (reg == 0x106) { colourBank = (d >> 8) & 0xE0;isLow = (d & 0x200) != 0; }
    if (reg == 0x104) readsColours = (d & 0x100) != 0;
    if (reg >= 0x180) {
        const int n = colourBank + (reg - 0x180) / 2;
        if (reg < 0x1C0) {
            if (readsColours) return;                                               // (They can be read, so not written)
            colours[1][n] = d;if (!isLow) colours[0][n] = d;
        }
    }
    _Change(reg,d,beam);
}
uint16_t LSAReadColour(int n) { return readsColours ? colours[isLow][colourBank + n] & 0xFFF : 0xFFFF; }

uint8_t *KEEPINRAM(LSAAddFetch)(int *block,int beam,int resolution,int fetchMode,int planes,int bytes,int *spare) {
    const int size = sizeof(BLOCK) + planes * bytes;
    *spare = bytes;
    if (line->data + size > MAX_DATA) return NULL;
    BLOCK *b = (BLOCK *)(line->bytes + line->data);
    b->beam = beam;b->resolution = resolution;b->fetchMode = fetchMode;b->planes = planes;b->stride = b->bytes = bytes;
    _Change(REG_FETCH,line->data,beam);
    line->data += (size + 3) & ~3;
    return (uint8_t *)(b + 1);
}

void KEEPINRAM(LSASprite)(int n,int beam,const uint16_t *a,const uint16_t *b) {
    if (line->data + 16 > MAX_DATA) return;
    memcpy(line->bytes + line->data,a,8);memcpy(line->bytes + line->data + 8,b,8);
    _Change(REG_SPRITE + n,line->data,beam);
    line->data += 16;
}

// *******************************************************************************************
//
//                                      Core 1's own
//
//      x is in low resolution pixels, as the display window's registers have it. The usual window starts at $81.
//
// *******************************************************************************************

#define X_BASE              (64)                                                    // The buffers start here
#define X_COUNT             (448)
#define CHANGE_X            (0)                                                     // From a write to where it is seen
//
//      PAL's 256 lines are 2 or 3 rows each, and NTSC's 240 are 3, which fills the display as a television would.
//
#define VIEW_TOP            (bus.isSixty ? 24 : 0x2C)
#define VIEW_LINES          (bus.isSixty ? 240 : 256)

static uint16_t con0,con1,con2,con3 = 0x0C00,con4 = 0x0011,fetchMode,diwStart,diwStop,diwHigh,clxcon,clxcon2;
static bool diwHighSet;
static uint32_t palette[256],half[256];                                             // $RRGGBB. half : 32 to 63 are 0 to 31's halves
static bool hamIsStale = true;                                                      // HAM's tables haven't its latest
static struct { uint16_t position,control;uint16_t a[4],b[4];int words;bool isArmed; } sprite[8];

static uint8_t raw[X_COUNT * 4 + 64] __attribute__((aligned(4)));                   // The planes' bits for each pixel
static uint8_t indexes[X_COUNT * 4 + 64] __attribute__((aligned(4)));               // Then its colour
static uint8_t chunky[2][X_COUNT * 4 + 256] __attribute__((aligned(4)));            // Each playfield, before it is scrolled
static uint16_t over[X_COUNT * 4 + 64] __attribute__((aligned(4)));                 // Sprites : colour, and which pair from bit 8
static uint8_t touched[X_COUNT * 4 + 64];                                           // For collisions : which pairs are there
static uint32_t spread[256][2];                                                     // A byte's bits, a byte each

typedef enum { MODE_BORDER,MODE_BLACK,MODE_COLOURS,MODE_HALF,MODE_HAM6,MODE_HAM8 } MODE;
typedef struct { int16_t from,to;uint8_t mode; } SEGMENT;
static SEGMENT segments[64];
static int segmentCount;
static int firstData;                                                               // Where the line's first bitplane data came : no sprites till then
static int firstShown;                                                              // The same, but where it is seen : until then it is the border, though the window is open
static int resolution;                                                              // Of the buffers, for this line : 0 to 2
static int viewLeft = 0x81 - 16,viewWidth = 352;
static volatile int wantCollisions = 0;
static volatile uint32_t collisions = 0;
static uint8_t dualColour[256],dualFront[256];                                      // For two playfields : colour, and which is in front
static bool dualIsReady = false;

static bool _IsHAM(void) { return (con0 & 0x0800) != 0 && !(con0 & 0x0400); }
static bool _IsDual(void) { return (con0 & 0x0400) != 0; }
static int _Planes(void) { return (con0 & 0x10) ? 8 : (con0 >> 12) & 7; }

static void _Dual(void) {
    static const uint8_t offsets[8] = { 0,2,4,8,16,32,64,128 };
    const int offset = offsets[(con3 >> 10) & 7],flip = con4 >> 8;
    for (int i = 0;i < 256;i++) {
        const int one = (i & 1) | ((i >> 1) & 2) | ((i >> 2) & 4) | ((i >> 3) & 8),two = ((i >> 1) & 1) | ((i >> 2) & 2) | ((i >> 3) & 4) | ((i >> 4) & 8);
        const bool isTwo = (two != 0) && (one == 0 || (con2 & 0x40));
        dualColour[i] = (isTwo ? two + offset : one) ^ flip;
        dualFront[i] = isTwo ? 2 : (one != 0) ? 1 : 0;
    }
    dualIsReady = true;
}

static void KEEPINRAM(_Colour)(int n,uint32_t d) {
    const int at = ((con3 >> 8) & 0xE0) + n;
    const uint32_t spreadOut = ((d & 0xF00) << 8) | ((d & 0xF0) << 4) | (d & 0xF);
    const uint32_t c = (con3 & 0x200) ? (palette[at] & 0xF0F0F0) | spreadOut : spreadOut * 0x11;
    palette[at] = c;hamIsStale = true;
    if (at < 32 || at >= 64) half[at] = c;
    if (at < 32) half[at + 32] = (c >> 1) & 0x7F7F7F;
}

// *******************************************************************************************
//
//                                  Bitplanes to pixels
//
// *******************************************************************************************

static inline __attribute__((always_inline)) void _ToPixels(const uint8_t *from,uint8_t *to,const int planes,int stride,int bytes,const int first,const int step) {
    WORD32 *out = (WORD32 *)to;
    for (int x = 0;x < bytes;x++) {
        uint32_t l = 0,h = 0;
        const uint8_t *b = from + (x ^ 1);
        for (int p = 0;p < planes;p++,b += stride) { const uint32_t *s = spread[*b];l |= s[0] << (first + p * step);h |= s[1] << (first + p * step); }
        *out++ = l;*out++ = h;
    }
}

/**
 * @brief      All the planes at once : 8 pixels are an 8 x 8 square of bits, turned over. Plane 0 is the last byte, so that
 *             it is turned about the other diagonal, and the first pixel comes out as the first byte.
 */
static inline __attribute__((always_inline)) void _Turn(const uint8_t *from,uint8_t *to,const int planes,int stride,int bytes) {
    WORD32 *out = (WORD32 *)to;
    for (int x = 0;x < bytes;x++) {
        uint32_t l = 0,h = 0,t;
        const uint8_t *b = from + (x ^ 1);
        h = (uint32_t)*b << 24;
        if (planes > 1) { b += stride;h |= (uint32_t)*b << 16; }
        if (planes > 2) { b += stride;h |= (uint32_t)*b << 8; }
        if (planes > 3) { b += stride;h |= *b; }
        if (planes > 4) { b += stride;l = (uint32_t)*b << 24; }
        if (planes > 5) { b += stride;l |= (uint32_t)*b << 16; }
        if (planes > 6) { b += stride;l |= (uint32_t)*b << 8; }
        if (planes > 7) { b += stride;l |= *b; }
        t = (h ^ (h >> 9)) & 0x00550055;h ^= t ^ (t << 9);
        t = (h ^ (h >> 18)) & 0x00003333;h ^= t ^ (t << 18);
        if (planes > 4) {
            t = (l ^ (l >> 9)) & 0x00550055;l ^= t ^ (t << 9);
            t = (l ^ (l >> 18)) & 0x00003333;l ^= t ^ (t << 18);
        }
        t = (l ^ (h >> 4)) & 0x0F0F0F0F;l ^= t;h ^= t << 4;
        *out++ = l;*out++ = h;
    }
}

static void KEEPINRAM(_ToPixelsAll)(const uint8_t *from,uint8_t *to,int planes,int stride,int bytes) {
    switch (planes) {                                                               // (Each is its own loop.)
        case 1:     _Turn(from,to,1,stride,bytes);break;
        case 2:     _Turn(from,to,2,stride,bytes);break;
        case 3:     _Turn(from,to,3,stride,bytes);break;
        case 4:     _Turn(from,to,4,stride,bytes);break;
        case 5:     _Turn(from,to,5,stride,bytes);break;
        case 6:     _Turn(from,to,6,stride,bytes);break;
        case 7:     _Turn(from,to,7,stride,bytes);break;
        case 8:     _Turn(from,to,8,stride,bytes);break;
    }
}

//
//      One playfield's planes, every other bit : the odd ones' are 0, 2, 4 and 6.
//
static void KEEPINRAM(_ToPixelsHalf)(const uint8_t *from,uint8_t *to,int planes,int stride,int bytes,int field) {
    switch (planes * 2 + field) {
        case 2:     _ToPixels(from,to,1,stride,bytes,0,2);break;
        case 3:     _ToPixels(from,to,1,stride,bytes,1,2);break;
        case 4:     _ToPixels(from,to,2,stride,bytes,0,2);break;
        case 5:     _ToPixels(from,to,2,stride,bytes,1,2);break;
        case 6:     _ToPixels(from,to,3,stride,bytes,0,2);break;
        case 7:     _ToPixels(from,to,3,stride,bytes,1,2);break;
        case 8:     _ToPixels(from,to,4,stride,bytes,0,2);break;
        case 9:     _ToPixels(from,to,4,stride,bytes,1,2);break;
    }
}

static int KEEPINRAM(_Arrives)(const BLOCK *b) {                                    // When its plane 1 comes, in quarters of a pixel
    static const int words[4] = { 1,2,2,4 };
    const int cycle = (8 >> b->resolution) * words[b->fetchMode];
    return (b->beam + ((cycle > 8) ? 8 : cycle)) * 8 + 4;
}

/**
 * @brief      Where a playfield's first pixel is, in quarters. Its scroll is a delay, and the data is taken when the
 *             beam's count is the same, in the width of a fetch.
 */
static int KEEPINRAM(_Start)(const BLOCK *b,int playfield) {
    const int s = playfield ? con1 >> 4 : con1;
    int delay = ((s & 15) << 2) | ((s >> 8) & 3) | (((s >> 10) & 3) << 6);          // In quarters of a pixel
    static const int words[4] = { 1,2,2,4 };
    const int width = (64 * words[b->fetchMode]) >> b->resolution;                  // and a fetch's
    const int start = _Arrives(b);
    delay = (delay - (start - 0x81 * 4)) & (width - 1);
    return start + delay;
}

static void KEEPINRAM(_Place)(const uint8_t *from,int at,int count,bool isAdded) {
    if (at < 0) { from -= at;count += at;at = 0; }
    if (at + count > X_COUNT << resolution) count = (X_COUNT << resolution) - at;
    if (count <= 0) return;
    if (!isAdded) memcpy(raw + at,from,count);
    else {
        uint8_t *to = raw + at;
        while (count > 0 && ((uintptr_t)to & 3) != 0) { *to++ |= *from++;count--; }
        const int off = (uintptr_t)from & 3;
        if (off == 0) for (;count >= 4;count -= 4,to += 4,from += 4) *(WORD32 *)to |= *(const WORD32 *)from;
        else {                                                                      // Words that are across two of its
            const WORD32 *f = (const WORD32 *)(from - off);
            uint32_t a = *f++;
            for (;count >= 4;count -= 4,to += 4,from += 4) { const uint32_t b = *f++;*(WORD32 *)to |= (a >> (off * 8)) | (b << (32 - off * 8));a = b; }
        }
        while (count-- > 0) *to++ |= *from++;
    }
}

static void KEEPINRAM(_PlaceWide)(const uint8_t *from,int at,int count,int times) { // Each pixel 2 or 4 times
    const int limit = X_COUNT << resolution;
    while (count > 0 && at < 0) {                                                   // (The first can be partly outside)
        for (int i = 0;i < times;i++) if (at + i >= 0) raw[at + i] |= *from;
        from++;count--;at += times;
    }
    if (count > (limit - at) / times) count = (limit - at) / times;
    uint8_t *to = raw + at;
    if (times == 2) for (;count > 0;count--,to += 2) { const uint8_t v = *from++;to[0] |= v;to[1] |= v; }
    else for (;count > 0;count--,to += 4) { const uint8_t v = *from++;to[0] |= v;to[1] |= v;to[2] |= v;to[3] |= v; }
}

static void KEEPINRAM(_Block)(const BLOCK *b) {
    const uint8_t *data = (const uint8_t *)(b + 1);
    const int count = b->bytes * 8;
    if (count > (int)sizeof(chunky[0])) return;
    const int one = _Start(b,0),two = _Start(b,1),shift = 2 - resolution;
    if (b->resolution != resolution) {                                              // The line is finer than this : make it so
        const int times = 1 << (resolution - b->resolution),at = (one - X_BASE * 4) >> shift;
        if (one == two || b->planes < 2) { _ToPixelsAll(data,chunky[0],b->planes,b->stride,b->bytes);_PlaceWide(chunky[0],at,count,times);return; }
        _ToPixelsHalf(data,chunky[0],(b->planes + 1) / 2,b->stride * 2,b->bytes,0);
        _ToPixelsHalf(data + b->stride,chunky[1],b->planes / 2,b->stride * 2,b->bytes,1);
        _PlaceWide(chunky[0],at,count,times);_PlaceWide(chunky[1],(two - X_BASE * 4) >> shift,count,times);
        return;
    }
    if (one == two || b->planes < 2) {
        _ToPixelsAll(data,chunky[0],b->planes,b->stride,b->bytes);
        _Place(chunky[0],(one - X_BASE * 4) >> shift,count,false);
        return;
    }
    _ToPixelsHalf(data,chunky[0],(b->planes + 1) / 2,b->stride * 2,b->bytes,0);
    _ToPixelsHalf(data + b->stride,chunky[1],b->planes / 2,b->stride * 2,b->bytes,1);
    _Place(chunky[0],(one - X_BASE * 4) >> shift,count,false);
    _Place(chunky[1],(two - X_BASE * 4) >> shift,count,true);
}

// *******************************************************************************************
//
//                      Pixels to colours : a stretch with the same settings
//
// *******************************************************************************************

static void _Segment(int from,int to,MODE mode) {
    if (from >= to) return;
    if (mode <= MODE_BLACK && (con3 & 2) && (con0 & 1)) memset(indexes + ((from - X_BASE) << resolution),0,(to - from) << resolution); // Sprites can go here
    if (segmentCount > 0 && segments[segmentCount - 1].mode == mode && segments[segmentCount - 1].to == from) { segments[segmentCount - 1].to = to;return; }
    if (segmentCount < 64) segments[segmentCount++] = (SEGMENT){ from,to,mode };
}

//
//      The window is opened when the beam is at its left, and shut when it is at its right, and is otherwise left as it was,
//      from one line to the next as well. So one whose right is before its left is shut only between them (Dragon Wars), and
//      one whose right is past the end of a line is never shut (AnotherWorld).
//
#define LAST_X              (0x1C7)
static bool isOpen = false;

static int KEEPINRAM(_NextEdge)(int x,int to) {                                     // Do those at x. Where the next is, or to
    int left = diwStart & 0xFF,right = (diwStop & 0xFF) | 0x100;
    if (diwHighSet) { left |= (diwHigh & 0x20) << 3;right = (diwStop & 0xFF) | ((diwHigh & 0x2000) >> 5); }
    if (x == right && right <= LAST_X) isOpen = false;
    if (x == left && left <= LAST_X) isOpen = true;
    if (left > x && left < to) to = left;
    if (right > x && right < to) to = right;
    return to;
}

static void KEEPINRAM(_Pass)(int from,int to) { while (from < to) from = _NextEdge(from,to); }

static void KEEPINRAM(_ConvertPart)(int a,int b,bool isShown) {
    if (a < X_BASE) a = X_BASE;
    if (b > X_BASE + X_COUNT) b = X_BASE + X_COUNT;
    if (a >= b) return;
    const MODE border = ((con3 & 0x20) && (con0 & 1)) ? MODE_BLACK : MODE_BORDER;
    if (!isShown || b <= firstShown) { _Segment(a,b,border);return; }
    if (a < firstShown) { _Segment(a,firstShown,border);a = firstShown; }
    const int planes = _Planes(),flip = con4 >> 8;
    const uint8_t *r = raw + ((a - X_BASE) << resolution);
    uint8_t *i = indexes + ((a - X_BASE) << resolution);
    int count = (b - a) << resolution;
    if (_IsHAM() && planes >= 5) {
        memset(i,0,count);                                                          // (Only sprites go here.)
        _Segment(a,b,(planes == 8) ? MODE_HAM8 : MODE_HAM6);
    } else if (_IsDual()) {
        if (!dualIsReady) _Dual();
        while (count-- > 0) *i++ = dualColour[*r++];
        _Segment(a,b,MODE_COLOURS);
    } else {
        if (flip == 0) memcpy(i,r,count); else while (count-- > 0) *i++ = *r++ ^ flip;
        _Segment(a,b,(planes == 6 && !(con2 & 0x200)) ? MODE_HALF : MODE_COLOURS);
    }
}

static void KEEPINRAM(_Convert)(int from,int to,bool inWindow) {
    while (from < to) {
        const int next = _NextEdge(from,to);
        _ConvertPart(from,next,isOpen && inWindow);
        from = next;
    }
}

// *******************************************************************************************
//
//                                          Sprites
//
// *******************************************************************************************

static bool isColliding;                                                            // Is touched[] wanted for this line ?
static int overFrom,overTo;                                                         // What of over[] is used, in the buffer's pixels

/**
 * @brief      Sprites that start in this stretch, last (behind) first. They are put in over[].
 */
static void KEEPINRAM(_Sprites)(int from,int to) {
    for (int n = 7;n >= 0;n--) {
        if (!sprite[n].isArmed) continue;
        const int x = (((sprite[n].position & 0xFF) << 1) | (sprite[n].control & 1)) + 1;
        if (x < from || x >= to) continue;
        const bool isAttached = (sprite[n | 1].control & 0x80) != 0 && sprite[n | 1].isArmed;
        const bool isBoth = isAttached && (sprite[n ^ 1].isArmed && ((sprite[n ^ 1].position ^ sprite[n].position) & 0xFF) == 0 && ((sprite[n ^ 1].control ^ sprite[n].control) & 1) == 0);
        if (isBoth && (n & 1)) continue;                                            // (Done with the even one.)
        const int size = (con3 >> 6) & 3,sub = (size < 2) ? 0 : size - 1;           // Its own resolution : 140, 70 or 35ns
        int at = (x - X_BASE) << resolution;
        if (resolution > 0) at += ((sprite[n].control >> 3) & 3) >> (2 - resolution);
        const int bank = (n & 1) ? (con4 & 15) << 4 : con4 & 0xF0,oddBank = (con4 & 15) << 4;
        const int width = sprite[n].words * 16;
        if (at < overFrom) overFrom = (at < 0) ? 0 : at;
        const int last = at + ((width << resolution) >> sub),limit = X_COUNT << resolution,pair = 1 << (n >> 1);
        if (last > overTo) overTo = last;
        const bool isMixed = isAttached && !isBoth && !(n & 1),isTouching = isColliding && (!(n & 1) || (clxcon & (0x1000 << (n >> 1))));
        const int up = (isAttached && !isBoth && (n & 1)) ? 2 : 0,colour = 0x8000 | ((n >> 1) << 8) | (isAttached ? oddBank : bank + (n >> 1) * 4);
        const bool isPlain = sub == resolution && !isMixed && !isTouching;          // One of its pixels is one of the line's
        for (int k = 0;k < width;k += 8) {                                          // 8 pixels at once : most are often empty
            const int w = k >> 4,down = 8 - (k & 8);
            const uint32_t *a = spread[(sprite[n].a[w] >> down) & 0xFF],*b = spread[(sprite[n].b[w] >> down) & 0xFF];
            union { uint32_t w[2];uint8_t b[8]; } v = { { a[0] | (b[0] << 1),a[1] | (b[1] << 1) } };
            if (isBoth) {
                a = spread[(sprite[n | 1].a[w] >> down) & 0xFF];b = spread[(sprite[n | 1].b[w] >> down) & 0xFF];
                v.w[0] |= (a[0] << 2) | (b[0] << 3);v.w[1] |= (a[1] << 2) | (b[1] << 3);
            }
            if ((v.w[0] | v.w[1]) == 0) continue;
            if (isPlain && at + k >= 0 && at + k + 8 <= limit) {
                uint16_t *to = over + at + k;
                #pragma GCC unroll 4
                for (int h = 0;h < 2;h++,to += 4) {
                    const uint32_t w = v.w[h];
                    if (w == 0) continue;
                    if (w & 0xFF) to[0] = colour | ((w & 0xFF) << up);
                    if (w & 0xFF00) to[1] = colour | (((w >> 8) & 0xFF) << up);
                    if (w & 0xFF0000) to[2] = colour | (((w >> 16) & 0xFF) << up);
                    if (w >> 24) to[3] = colour | ((w >> 24) << up);
                }
                continue;
            }
            for (int i = 0;i < 8;i++) {
                if (v.b[i] == 0) continue;
                const int o = colour | (v.b[i] << up);                              // (A pair that isn't together mixes where it is.)
                int p = at + (((k + i) << resolution) >> sub),end = at + (((k + i + 1) << resolution) >> sub);
                if (p < 0) p = 0;
                if (end > limit) end = limit;
                for (;p < end;p++) {
                    over[p] = (isMixed && ((over[p] ^ o) & 0xFFF0) == 0) ? over[p] | o : o;
                    if (isTouching) touched[p] |= pair;
                }
            }
        }
    }
    if (overTo > X_COUNT << resolution) overTo = X_COUNT << resolution;
}

/**
 * @brief      Put them over the picture, or behind it.
 */
static void KEEPINRAM(_PutSprites)(void) {
    const bool isDual = _IsDual(),onBorder = (con3 & 2) && (con0 & 1);
    const int one = con2 & 7,two = (con2 >> 3) & 7;
    if (isDual && !dualIsReady) _Dual();
    for (int s = 0;s < segmentCount;s++) {
        if (segments[s].mode <= MODE_BLACK && !onBorder) continue;
        if (segments[s].to <= firstData) continue;
        int from = (segments[s].from - X_BASE) << resolution,to = (segments[s].to - X_BASE) << resolution;
        if (from < overFrom) from = overFrom;
        if (from < (firstData - X_BASE) << resolution) from = (firstData - X_BASE) << resolution;
        if (to > overTo) to = overTo;
        if (!isDual && segments[s].mode > MODE_BLACK) {                             // Most often
            for (int i = from;i < to;i++) {
                const int o = over[i];
                if (o != 0) { if (raw[i] == 0 || ((o >> 8) & 3) < two) indexes[i] = o; }
                else while (i + 2 < to && (i & 1) && *(const WORD32 *)(over + i + 1) == 0) i += 2;
            }
            continue;
        }
        for (int i = from;i < to;i++) {
            const int o = over[i];
            if (o == 0) {                                                           // (Two at once)
                while (i + 2 < to && !(i & 1) && *(const WORD32 *)(over + i) == 0) i += 2;
                if (over[i] == 0) continue;
                i--;continue;
            }
            const int r = raw[i],pair = (o >> 8) & 3;
            bool isSeen = r == 0 || segments[s].mode <= MODE_BLACK;
            if (!isSeen) isSeen = isDual ? (dualFront[r] == 0 || pair < ((dualFront[r] == 1) ? one : two)) : pair < two;
            if (isSeen) indexes[i] = o;
        }
    }
}

/**
 * @brief      What touches what in this line : only done if a program has been looking.
 */
static void _Collide(void) {
    const uint32_t enable = ((clxcon >> 6) & 0x3F) | (clxcon2 & 0xC0),match = (clxcon & 0x3F) | ((clxcon2 & 3) << 6);
    uint32_t found = 0;
    for (int s = 0;s < segmentCount;s++) {
        if (segments[s].mode <= MODE_BLACK) continue;
        for (int i = (segments[s].from - X_BASE) << resolution;i < (segments[s].to - X_BASE) << resolution;i++) {
            const uint32_t wrong = (raw[i] ^ match) & enable;
            const bool odd = (wrong & 0x55) == 0,even = (wrong & 0xAA) == 0;
            const int t = touched[i];
            if (odd && even) found |= 1;
            if (t == 0) continue;
            if (odd && even) found |= t << 1;                                       // (The chip is like that.)
            if (even) found |= t << 5;
            if ((t & 3) == 3) found |= 1 << 9;
            if ((t & 5) == 5) found |= 1 << 10;
            if ((t & 9) == 9) found |= 1 << 11;
            if ((t & 6) == 6) found |= 1 << 12;
            if ((t & 10) == 10) found |= 1 << 13;
            if ((t & 12) == 12) found |= 1 << 14;
        }
    }
    __sync_fetch_and_or(&collisions,found);
}

uint16_t LSAReadCollisions(void) {
    wantCollisions = 100;                                                           // Frames, from now
    LSAWait();
    return __sync_fetch_and_and(&collisions,0) | 0x8000;
}

// *******************************************************************************************
//
//                                      To the display
//
//      A low resolution pixel is 3 of the display's. Two high resolution ones are 3, the middle one mixed ; and four super
//      high ones.
//
// *******************************************************************************************

#define MIX(a,b)        ((((a) ^ (b)) >> 1 & 0x7F7F7F) + ((a) & (b)))
#define FOUR(a,b,c,d)   { to[0] = (a) | ((b) << 24);to[1] = ((b) >> 8) | ((c) << 16);to[2] = ((c) >> 16) | ((d) << 8);to += 3; }

static inline void _Pixel(uint8_t *p,uint32_t c) { p[0] = c;p[1] = c >> 8;p[2] = c >> 16; }

static void KEEPINRAM(_One)(uint8_t *row,int x,const uint8_t *i,const uint32_t *p) { // One low resolution pixel's worth
    uint8_t *to = row + (x - viewLeft) * 9;
    if (resolution == 0) { const uint32_t c = p[i[0]];_Pixel(to,c);_Pixel(to + 3,c);_Pixel(to + 6,c); }
    else if (resolution == 1) { const uint32_t a = p[i[0]],b = p[i[1]];_Pixel(to,a);_Pixel(to + 3,MIX(a,b));_Pixel(to + 6,b); }
    else { const uint32_t a = p[i[0]],b = p[i[1]],c = p[i[2]],d = p[i[3]];_Pixel(to,MIX(a,b));_Pixel(to + 3,MIX(b,c));_Pixel(to + 6,MIX(c,d)); }
}

static void KEEPINRAM(_Out)(uint8_t *row,int from,int to_,const uint32_t *p) {
    const uint8_t *i = indexes + ((from - X_BASE) << resolution);
    const int step = 1 << resolution;
    int x = from;
    while (x < to_ && ((x - viewLeft) & 3) != 0) { _One(row,x++,i,p);i += step; }
    WORD32 *to = (WORD32 *)(row + (x - viewLeft) * 9);
    if (resolution == 0) {
        for (;x + 4 <= to_;x += 4,i += 4) {
            const uint32_t a = p[i[0]],b = p[i[1]],c = p[i[2]],d = p[i[3]];
            FOUR(a,a,a,b);FOUR(b,b,c,c);FOUR(c,d,d,d);
        }
    } else if (resolution == 1) {
        for (;x + 4 <= to_;x += 4,i += 8) {
            const uint32_t a = p[i[0]],b = p[i[1]],c = p[i[2]],d = p[i[3]],e = p[i[4]],f = p[i[5]],g = p[i[6]],h = p[i[7]];
            FOUR(a,MIX(a,b),b,c);FOUR(MIX(c,d),d,e,MIX(e,f));FOUR(f,g,MIX(g,h),h);
        }
    } else {
        #define THREE(n,x,y,z) const uint32_t n##0 = p[i[x]],n##1 = p[i[x + 1]],n##2 = p[i[x + 2]],n##3 = p[i[x + 3]],y = MIX(n##0,n##1),z = MIX(n##1,n##2),n = MIX(n##2,n##3)
        for (;x + 4 <= to_;x += 4,i += 16) {
            THREE(a,0,b,c);THREE(d,4,e,f);THREE(g,8,h,j);THREE(k,12,l,m);
            FOUR(b,c,a,e);FOUR(f,d,h,j);FOUR(g,l,m,k);
        }
    }
    while (x < to_) { _One(row,x++,i,p);i += step; }
}

static uint32_t held;                                                               // HAM's last colour
static int heldAt;                                                                  // and where that was

//
//      Each value keeps some of the colour before it and adds the rest. Those that take a colour from the palette keep
//      none, and are made again when it has changed.
//
static uint32_t hamKeep[256],hamAdd[256];
static int hamPlanes = 0;                                                           // They are for this many

static void _HAMTables(int planes) {
    static const uint8_t shifts[4] = { 0,0,16,8 };                                  // Palette, blue, red, green
    for (int v = 0;v < 256;v++) {
        const int what = (planes == 8) ? v & 3 : (v >> 4) & 3;
        const uint32_t d = (planes == 8) ? v & 0xFC : (v & 15) * 0x11,all = (planes == 8) ? 0xFC : 0xFF;
        hamKeep[v] = (what == 0) ? 0 : ~(all << shifts[what]);
        hamAdd[v] = d << shifts[what];
    }
    hamPlanes = planes;hamIsStale = true;
}

static void KEEPINRAM(_OutHAM)(uint8_t *row,int from,int to_,bool is8) {
    const int count = (to_ - from) << resolution,base = (from - X_BASE) << resolution;
    const uint32_t flip = con4 >> 8;
    const uint8_t *r = raw + base,*i = indexes + base;
    static uint32_t rgb[X_COUNT * 4];
    if (hamPlanes != (is8 ? 8 : 6)) _HAMTables(is8 ? 8 : 6);
    if (hamIsStale) {
        hamIsStale = false;
        if (is8) for (int n = 0;n < 64;n++) hamAdd[n * 4] = palette[n];
        else for (int n = 0;n < 16;n++) hamAdd[n] = hamAdd[n + 64] = hamAdd[n + 128] = hamAdd[n + 192] = palette[n];
    }
    if (heldAt != from) held = palette[0];
    heldAt = to_;
    uint32_t c = held;
    if (resolution == 1 && overFrom >= overTo && ((from - viewLeft) & 3) == 0 && ((to_ - from) & 3) == 0) { // As below, at once
        WORD32 *to = (WORD32 *)(row + (from - viewLeft) * 9);
        #define NEXT(n,i)  { const uint32_t v = r[i] ^ flip;c = (c & hamKeep[v]) | hamAdd[v]; } const uint32_t n = c
        for (const uint8_t *end = r + count;r < end;r += 8) {
            NEXT(p0,0);NEXT(p1,1);NEXT(p2,2);FOUR(p0,MIX(p0,p1),p1,p2);
            NEXT(p3,3);NEXT(p4,4);NEXT(p5,5);FOUR(MIX(p2,p3),p3,p4,MIX(p4,p5));
            NEXT(p6,6);NEXT(p7,7);FOUR(p5,p6,MIX(p6,p7),p7);
        }
        held = c;
        return;
    }
    for (int x = 0;x < count;x++) { const uint32_t v = r[x] ^ flip;c = (c & hamKeep[v]) | hamAdd[v];rgb[x] = c; }
    held = c;
    const int end = (overTo - base < count) ? overTo - base : count;                // Sprites, if there are any here
    for (int x = (overFrom > base) ? overFrom - base : 0;x < end;x++) if (i[x] != 0) rgb[x] = palette[i[x]];

    const uint32_t *p = rgb;
    int x = from;
    #define ONE_HAM { uint8_t *o = row + (x++ - viewLeft) * 9; \
        if (resolution == 0) { _Pixel(o,p[0]);_Pixel(o + 3,p[0]);_Pixel(o + 6,p[0]); } \
        else if (resolution == 1) { _Pixel(o,p[0]);_Pixel(o + 3,MIX(p[0],p[1]));_Pixel(o + 6,p[1]); } \
        else { _Pixel(o,MIX(p[0],p[1]));_Pixel(o + 3,MIX(p[1],p[2]));_Pixel(o + 6,MIX(p[2],p[3])); } \
        p += 1 << resolution; }
    while (x < to_ && ((x - viewLeft) & 3) != 0) ONE_HAM
    WORD32 *to = (WORD32 *)(row + (x - viewLeft) * 9);
    if (resolution == 0) {
        for (;x + 4 <= to_;x += 4,p += 4) {
            const uint32_t a = p[0],b = p[1],c = p[2],d = p[3];
            FOUR(a,a,a,b);FOUR(b,b,c,c);FOUR(c,d,d,d);
        }
    } else if (resolution == 1) {
        for (;x + 4 <= to_;x += 4,p += 8) {
            const uint32_t a = p[0],b = p[1],c = p[2],d = p[3],e = p[4],f = p[5],g = p[6],h = p[7];
            FOUR(a,MIX(a,b),b,c);FOUR(MIX(c,d),d,e,MIX(e,f));FOUR(f,g,MIX(g,h),h);
        }
    }
    while (x < to_) ONE_HAM
}

static void KEEPINRAM(_Fill)(uint8_t *row,int from,int to,uint32_t c) {
    uint8_t *p = row + (from - viewLeft) * 9,*end = row + (to - viewLeft) * 9;
    while (p < end && ((uintptr_t)p & 3) != 0) { _Pixel(p,c);p += 3; }
    const uint32_t a = c | (c << 24),b = (c >> 8) | (c << 16),d = (c >> 16) | (c << 8);
    for (;p + 12 <= end;p += 12) { WORD32 *w = (WORD32 *)p;w[0] = a;w[1] = b;w[2] = d; }
    for (;p < end;p += 3) _Pixel(p,c);
}

/**
 * @brief      A stretch where the colours don't change.
 */
static void KEEPINRAM(_Show)(uint8_t *row,int from,int to) {
    if (from < viewLeft) from = viewLeft;
    if (to > viewLeft + viewWidth) to = viewLeft + viewWidth;
    for (int s = 0;s < segmentCount && from < to;s++) {
        const int a = (segments[s].from > from) ? segments[s].from : from,b = (segments[s].to < to) ? segments[s].to : to;
        if (a >= b) continue;
        switch (segments[s].mode) {
            case MODE_BORDER:   if (overFrom < overTo && (con3 & 2) && (con0 & 1)) _Out(row,a,b,palette); else _Fill(row,a,b,palette[0]);
                                break;
            case MODE_BLACK:    _Fill(row,a,b,0);break;
            case MODE_COLOURS:  _Out(row,a,b,palette);break;
            case MODE_HALF:     _Out(row,a,b,half);break;
            case MODE_HAM6:     _OutHAM(row,a,b,false);break;
            case MODE_HAM8:     _OutHAM(row,a,b,true);break;
        }
    }
}

// *******************************************************************************************
//
//                                          A line
//
// *******************************************************************************************

static void KEEPINRAM(_Register)(const LINE *l,const CHANGE *c) {
    const uint32_t d = c->value;
    if (c->reg >= REG_SPRITE) {
        const int n = c->reg - REG_SPRITE;
        static const int words[4] = { 1,2,2,4 };
        memcpy(sprite[n].a,l->bytes + d,8);memcpy(sprite[n].b,l->bytes + d + 8,8);
        sprite[n].words = words[(fetchMode >> 2) & 3];sprite[n].isArmed = true;
        return;
    }
    switch (c->reg) {
        case 0x08E: diwStart = d;diwHighSet = false;break;
        case 0x090: diwStop = d;diwHighSet = false;break;
        case 0x1E4: diwHigh = d;diwHighSet = true;break;
        case 0x098: clxcon = d;clxcon2 = 0;break;
        case 0x10E: clxcon2 = d;break;
        case 0x100: con0 = d;break;
        case 0x102: con1 = d;break;
        case 0x104: con2 = d;dualIsReady = false;break;
        case 0x106: con3 = d;dualIsReady = false;break;
        case 0x10C: con4 = d;dualIsReady = false;break;
        case 0x1FC: fetchMode = d;break;
        default:
            if (c->reg >= 0x140 && c->reg < 0x180) {
                const int n = (c->reg - 0x140) / 8;
                switch (c->reg & 6) {
                    case 0: sprite[n].position = d;break;
                    case 2: sprite[n].control = d;sprite[n].isArmed = false;break;
                    case 4: for (int i = 0;i < 4;i++) sprite[n].a[i] = d;
                            if (sprite[n].words == 0) sprite[n].words = 1;
                            sprite[n].isArmed = true;break;
                    case 6: for (int i = 0;i < 4;i++) sprite[n].b[i] = d;
                            break;
                }
            }
    }
}

static bool inWindow = false;

static void KEEPINRAM(_Draw)(LINE *l) {
    const uint16_t before = con3;
    if (l->isFirst) { inWindow = false;if (wantCollisions > 0) wantCollisions--; }
    const int y = l->line - VIEW_TOP;
    const bool isSeen = l->isDrawn && y >= 0 && y < VIEW_LINES,isWanted = isSeen || wantCollisions > 0;
    #define X_OF(c) (((c)->reg >= REG_FETCH) ? 0 : (c)->beam * 2 + CHANGE_X)

    int top = diwStart >> 8,bottom = (diwStop >> 8) | ((diwStop & 0x8000) ? 0 : 0x100);
    if (diwHighSet) { top = (diwStart >> 8) | ((diwHigh & 7) << 8);bottom = (diwStop >> 8) | (diwHigh & 0x700); }
    if (l->line == top) inWindow = true;
    if (l->line == bottom) inWindow = false;

    if (!isWanted) {                                                                // Only the registers, and whether it is open
        int passed = 0;
        for (int i = 0;i < l->changes;i++) {
            const CHANGE *c = &l->change[i];
            if ((c->reg == 0x08E || c->reg == 0x090 || c->reg == 0x1E4) && X_OF(c) > passed) { _Pass(passed,X_OF(c));passed = X_OF(c); }
            if (c->reg >= 0x180 && c->reg < 0x1C0) _Colour((c->reg - 0x180) / 2,c->value); else if (c->reg != REG_FETCH) _Register(l,c);
        }
        _Pass(passed,X_BASE + X_COUNT);
        return;
    }
    isColliding = wantCollisions > 0;
    firstData = firstShown = 1000;
    resolution = 0;                                                                 // As fine as the finest of it
    for (int i = 0;i < l->changes;i++) if (l->change[i].reg == REG_FETCH) {
        const BLOCK *b = (const BLOCK *)(l->bytes + l->change[i].value);
        if (b->resolution > resolution) resolution = b->resolution;
        if (firstData == 1000) { firstData = b->beam * 2;firstShown = _Arrives(b) >> 2; }
    }
    bool isFiner = (con3 & 0x80) != 0;                                              // Sprites can be finer than the planes
    for (int i = 0;i < l->changes;i++) if (l->change[i].reg == 0x106 && (l->change[i].value & 0x80)) isFiner = true;
    if (isFiner && firstData != 1000 && resolution < 2) {
        const int wanted = ((con3 >> 6) & 3) - 1;
        bool any = false;
        for (int n = 0;n < 8;n++) any |= sprite[n].isArmed;
        for (int i = 0;i < l->changes;i++) any |= l->change[i].reg >= REG_SPRITE;
        if (any && wanted > resolution) resolution = wanted;
    }
    memset(raw,0,X_COUNT << resolution);
    segmentCount = 0;overFrom = X_COUNT * 4;overTo = 0;
    //
    //      First everything but the colours : each stretch, till something changes.
    //
    int convertedTo = 0,spritesTo = 0;
    for (int i = 0;i < l->changes;i++) {
        const CHANGE *c = &l->change[i];
        if (c->reg >= 0x180 && c->reg < 0x1C0) continue;
        int x = X_OF(c);
        if (c->reg == REG_FETCH) {                                                  // (With the scroll as it is by then)
            _Block((const BLOCK *)(l->bytes + c->value));
            continue;
        }
        if (c->reg >= 0x140 && c->reg < 0x180) {
            x += 2;                                                                 // (A sprite about to start still does.)
            if (x > spritesTo) {
                if (overTo == 0) { memset(over,0,sizeof(over[0]) * (X_COUNT << resolution));if (isColliding) memset(touched,0,X_COUNT << resolution);overTo = 1; }
                _Sprites(spritesTo,x);spritesTo = x;
            }
        } else if (x > convertedTo && c->reg != 0x102 && c->reg != 0x098 && c->reg != 0x10E) {
            _Convert(convertedTo,x,inWindow);convertedTo = x;
        }
        _Register(l,c);
    }
    _Convert(convertedTo,X_BASE + X_COUNT,inWindow);
    bool anySprites = overTo != 0;
    for (int n = 0;n < 8;n++) anySprites |= sprite[n].isArmed;
    if (anySprites) {
        if (overTo == 0) { memset(over,0,sizeof(over[0]) * (X_COUNT << resolution));if (isColliding) memset(touched,0,X_COUNT << resolution); }
        _Sprites(spritesTo,1000);
        _PutSprites();
    }
    if (isColliding) { if (!anySprites) memset(touched,0,X_COUNT << resolution);_Collide(); }
    //
    //      Then the colours. (The bank they are for is as it was at each, so that is followed again.)
    //
    if (isSeen && redraw) {
        redraw = false;
        memset(DSPGetFrameBuffer(),0,DSP_STRIDE * DSP_HEIGHT);DSPFlush(0,DSP_HEIGHT);
    }
    uint8_t *row = isSeen ? DSPRowBuffer() : NULL;                                  // (One taken must be output, or it is never
    const int left = (DSP_WIDTH - viewWidth * 3) / 2 * 3;                           // given back : soon there are none.)
    uint8_t *to = isSeen ? row + left : NULL;
    const uint16_t last = con3;
    int shown = viewLeft;
    con3 = before;held = palette[0];heldAt = -1;
    for (int i = 0;i < l->changes;i++) {
        const CHANGE *c = &l->change[i];
        if (c->reg == 0x106) { con3 = c->value;continue; }
        if (c->reg < 0x180 || c->reg >= 0x1C0) continue;
        const int x = X_OF(c);
        if (isSeen && x > shown) { const uint16_t was = con3;con3 = last;_Show(to,shown,x);con3 = was;shown = x; }
        _Colour((c->reg - 0x180) / 2,c->value);
    }
    con3 = last;
    if (!isSeen) return;
    _Show(to,shown,viewLeft + viewWidth);
    int from,end;                                                                   // Lines are 2 or 3 rows, to fill 720
    const int rows = bus.isSixty ? 48 : 45;                                         // Sixteenths, in a line
    if (con0 & 4) { const int n = y * 2 + (l->isLong ? 0 : 1);from = n * rows / 32;end = (n + 1) * rows / 32; }
    else { from = y * rows / 16;end = (y + 1) * rows / 16; }
    DSPRowOutput(row,left,viewWidth * 9,from,end - from);
}

#ifndef RUNTIME
static void _Task(void *p) {
    while (true) {
        if (done == made) {                                                         // Asleep for a tick, or till some are waiting
            isAsleep = true;ulTaskNotifyTake(pdTRUE,1);isAsleep = false;
            continue;
        }
        while (done != made) { _Draw(&lines[done % LINES]);__sync_synchronize();done++; }
    }
}
#endif

// *******************************************************************************************

void LSARedraw(void) { redraw = true; }
void LSASetView(int left,int width) { viewLeft = left;viewWidth = width;redraw = true; }

void LSAReset(void) {
    LSAWait();                                                                      // (The line it is in goes on : a program can do a RESET.)
    con0 = con1 = con2 = clxcon = clxcon2 = fetchMode = diwStart = diwStop = diwHigh = 0;con3 = 0x0C00;con4 = 0x0011;
    diwHighSet = dualIsReady = inWindow = isOpen = false;
    colourBank = 0;isLow = readsColours = false;
    memset(sprite,0,sizeof(sprite));
}

bool LSAInitialise(void) {
    static bool isReady = false;
    if (isReady) return true;
    isReady = true;
    for (int i = 0;i < 256;i++) {
        uint8_t *p = (uint8_t *)spread[i];
        for (int b = 0;b < 8;b++) p[b] = (i >> (7 - b)) & 1;
    }
    #ifndef RUNTIME
    xTaskCreatePinnedToCore(_Task,"lisa",4096,NULL,5,&task,1);
    DSPSetWait(LSAWait);                                                            // Before the display is read
    #endif
    return true;
}
