// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      audio.c
//      Purpose :   Four channels of sound.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each line, every channel is moved on by its 227 clocks, and what it puts out is added up over each sample of the
//      sound output, so nothing is missed between samples. DMA is one word a line for each channel, as a real one's.
//

#include <string.h>
#include "paula_module.h"
#include "alice_module.h"

#define RING                (4096)                                                  // Samples waiting to be played, a power of 2
#define AHEAD               (1100)                                                  // How many there usually are

typedef struct {
    uint32_t start,pointer;
    uint16_t length,left,period,volume,data,next;
    bool isOn,isDMA,hasNext,isLow;                                                  // isLow : it is on the second byte
    bool isManual;                                                                  // The CPU is feeding it
    int count;                                                                      // Clocks to its next
    int8_t out;
} CHANNEL;

static CHANNEL channel[4];
static int16_t ring[RING][2];
static volatile uint32_t ringIn = 0,ringOut = 0;
static int rate = 48000,separation = 100;
static uint32_t step = 0,into = 0;                                                  // Clocks in a sample, and into this one (x 256)
static int32_t sum[2];
static bool filterOn = true;
static int32_t filtered[2][2],last[2];

void AUDSetRate(int hertz) { rate = hertz;step = (uint32_t)((uint64_t)AMI_CLOCK * 256 / hertz); }
void AUDSetFilter(bool on) { filterOn = on; }
void AUDSetSeparation(int percent) { separation = percent; }
int AUDGetSeparation(void) { return separation; }

void AUDReset(void) {
    memset(channel,0,sizeof(channel));
    for (int i = 0;i < 4;i++) channel[i].period = 0xFFFF;
    if (step == 0) AUDSetRate(rate);
}

static void KEEPINRAM(_Fetch)(int n) {
    CHANNEL *c = &channel[n];
    c->next = AMIChip16(c->pointer);c->hasNext = true;
    c->pointer += 2;
    if (--c->left == 0) { c->pointer = c->start;c->left = c->length;PAUSetRequest(INT_AUD0 + n); }
}

void AUDChangedDMA(uint16_t was) {
    for (int n = 0;n < 4;n++) {
        CHANNEL *c = &channel[n];
        const bool on = ALCDMA(1 << n);
        if (on == c->isDMA) continue;
        c->isDMA = on;
        if (on) {
            c->pointer = c->start;c->left = c->length;
            c->hasNext = false;c->isOn = true;c->isManual = false;c->isLow = true;c->count = 0;
            _Fetch(n);
            PAUSetRequest(INT_AUD0 + n);                                            // (It has what it needs : they can be changed.)
        } else { c->isOn = false;c->out = 0; }
    }
}

void AUDWrite(int n,int reg,uint16_t d) {
    CHANNEL *c = &channel[n];
    switch (reg) {
        case 0:     c->start = (c->start & 0xFFFF) | ((d & 0x1F) << 16);break;
        case 1:     c->start = (c->start & 0xFFFF0000) | (d & 0xFFFE);break;
        case 2:     c->length = d;break;
        case 3:     c->period = d;break;
        case 4:     c->volume = (d & 0x40) ? 64 : d & 0x3F;break;
        case 5:
            c->next = d;c->hasNext = true;
            if (!c->isDMA && !c->isOn) { c->isOn = c->isManual = true;c->isLow = true;c->count = 0; }
            break;
    }
}

/**
 * @brief      A channel's next byte. One can be the next one's volume or period instead of being heard.
 */
static void KEEPINRAM(_Next)(int n) {
    CHANNEL *c = &channel[n];
    const int attached = (paula.adkcon >> n) & 0x11;
    if (c->isLow) {
        if (!c->hasNext) {                                                          // The CPU didn't give it another
            if (c->isManual) { c->isOn = c->isManual = false;c->out = 0;return; }
        } else { c->data = c->next;c->hasNext = false; }
        if (c->isManual) PAUSetRequest(INT_AUD0 + n);
        c->isLow = false;
        if (attached != 0 && n < 3) {
            if (attached & 1) AUDWrite(n + 1,4,c->data);
            if (attached & 0x10) AUDWrite(n + 1,3,c->data);
        }
        c->out = c->data >> 8;
    } else { c->isLow = true;c->out = c->data; }
    if (attached != 0) c->out = 0;
    int period = c->period;
    if (period == 0) period = 0x10000;
    c->count += (period < 113) ? 113 : period;                                      // (Quicker than DMA can feed it)
}

static void KEEPINRAM(_Put)(void) {
    for (int s = 0;s < 2;s++) {
        int32_t v = sum[s] / (int32_t)(step >> 8);
        sum[s] = 0;
        last[s] = v;
        if (filterOn) {                                                             // Two poles, at about 3.3kHz
            filtered[s][0] += ((v << 4) - filtered[s][0]) * 23 >> 6;
            filtered[s][1] += (filtered[s][0] - filtered[s][1]) * 23 >> 6;
            v = filtered[s][1] >> 4;
        }
        ring[ringIn & (RING - 1)][s] = v;
    }
    if (ringIn - ringOut < RING - 1) ringIn++;
}

void KEEPINRAM(AUDLine)(void) {
    int32_t bins[8][2];
    const uint32_t before = into;
    memset(bins,0,sizeof(bins));
    for (int n = 0;n < 4;n++) {
        CHANNEL *c = &channel[n];
        if (!c->isOn) continue;
        if (c->isDMA && !c->hasNext) _Fetch(n);                                     // Its word for this line
        const int side = (n == 0 || n == 3) ? 0 : 1;
        uint32_t at = before;                                                       // Along the samples, x 256
        int left = AMI_LINE;
        while (left > 0) {
            if (c->count <= 0) { _Next(n);if (!c->isOn) break; }
            int run = (c->count < left) ? c->count : left;
            c->count -= run;left -= run;
            const int v = c->out * c->volume * 2;                                   // 14 bits, so two fit
            uint32_t length = run << 8;
            while (length > 0) {
                const uint32_t bin = at / step,room = (bin + 1) * step - at,some = (length < room) ? length : room;
                if (bin < 8) bins[bin][side] += v * (int32_t)(some >> 4);
                at += some;length -= some;
            }
            if (c->isDMA && !c->hasNext && left > 0 && c->isLow == false && c->period < AMI_LINE / 2) _Fetch(n);
        }
    }
    uint32_t end = before + (AMI_LINE << 8);
    int bin = 0;
    while (true) {
        sum[0] += bins[bin][0] >> 4;sum[1] += bins[bin][1] >> 4;
        if (end < step) break;
        end -= step;bin++;
        _Put();
    }
    into = end;
}

/**
 * @brief      The sound output wants some. The two clocks aren't quite the same, so it is stretched by a sample now and then.
 */
void AUDFill(int16_t *stereo,int frames) {
    static int16_t held[2] = { 0,0 };
    static bool isPlaying = false;
    uint32_t have = ringIn - ringOut;
    if (have > AHEAD * 3) { ringOut += have - AHEAD;have = AHEAD; }                 // Far too many : it was run faster
    if (!isPlaying && have < AHEAD) have = 0; else isPlaying = true;
    if (have < (uint32_t)frames) isPlaying = false;
    const int extra = (have > AHEAD + AHEAD / 2) ? 1 : (have < AHEAD / 2) ? -1 : 0;
    for (int i = 0;i < frames;i++) {
        if (have > 0 && !(extra < 0 && i == frames / 2)) {
            held[0] = ring[ringOut & (RING - 1)][0];held[1] = ring[ringOut & (RING - 1)][1];
            ringOut++;have--;
        }
        if (extra > 0 && i == frames / 2 && have > 0) { ringOut++;have--; }
        const int mid = (held[0] + held[1]) / 2;
        stereo[i * 2] = mid + (held[0] - mid) * separation / 100;
        stereo[i * 2 + 1] = mid + (held[1] - mid) * separation / 100;
    }
}
