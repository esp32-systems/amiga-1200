// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drive.c
//      Purpose :   The CD drive, and the part of Akiko that talks to it.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This is worked out from the CD32's own cd.device, which is in its ROM.
//
//      Commands and replies go through two rings of 256 bytes in memory, the replies at $14's address and the commands 512 after
//      it. Each is a byte with the command in its low 4 bits, and what it needs, and a byte that makes them add up to $FF. The
//      high 4 bits are the sender's own, and come back in the reply. What the drive says by itself has 0 there.
//
//      Sectors go to one of 16 places, 4K apart, from $10's address. A program sets a place's bit in $20 when it can be used. A
//      whole sector is put there, but its first 4 bytes are a count, 0 to 31, from when reading began.
//
//      $04 interrupts, read only (31 subcode, 28 replies have come up to $1F, 27 commands have gone up to $1D, 26 a sector)
//      $08 which of those are wanted           $18 (write) the subcode's has been seen
//      $10 where sectors go                    $19 commands sent so far       $1D and up to where
//      $14 where the rings are                 $1A replies so far             $1F and up to where
//      $20 which places can be used            $24 what is on (31 subcode, 26 sectors)
//

#include <string.h>
#include <stdlib.h>
#include "akiko_local.h"
#include "chipset_module.h"
#include "cpu_module.h"

#define INT_SUBCODE         (0x80000000)
#define INT_REPLY           (0x10000000)
#define INT_SENT            (0x08000000)
#define INT_SECTOR          (0x04000000)
#define INT_LATE            (0x02000000)
#define ON_SECTORS          (0x04000000)

#define MS                  (bus.clock / 1000)
#define COMMAND_TIME        (MS * 2)
#define SEEK_TIME           (MS * 100)
#define CHANGE_TIME         (MS * 1500)                                             // Opening the lid, and shutting it

#define IS_THERE            (0x01)                                                  // Status : a disc,
#define IS_READY            (0x02)
#define IS_PLAYING          (0x08)
#define IS_WRONG            (0x80)

typedef enum { IDLE,CONTENTS,READING,PLAYING } STATE;

static struct {
    uint32_t request,enable,sectors,rings,on;
    uint16_t places;
    uint8_t sent,sendTo,received,receiveTo;
    STATE state;
    bool isPaused;
    int sector,end,count,step,entry;
    int time;                                                                       // Of a sector
    int64_t commandAt,sectorAt,changeAt;
    uint8_t reply[1024];
    uint32_t replyIn,replyOut;
} drive;

//
//      The CD's music, on its way to core 1.
//
#define RING                (8192)                                                  // A power of 2
#define START_AT            (2400)                                                  // It waits for this many
static int16_t (*music)[2] = NULL;
static volatile uint32_t musicIn = 0,musicOut = 0;
static volatile bool isMuted = false;

void AKISetMute(bool on) { isMuted = on; }

// *******************************************************************************************
//
//                                  Memory, and interrupts
//
// *******************************************************************************************

static uint8_t _Read8(uint32_t a) {
    const uint8_t *p = cpu.readPage[(a >> 16) & 0xFF];
    return (p == NULL) ? 0 : p[(a & 0xFFFF) ^ 1];
}
static void _Write8(uint32_t a,uint8_t d) {
    uint8_t *p = cpu.writePage[(a >> 16) & 0xFF];
    if (p != NULL) p[(a & 0xFFFF) ^ 1] = d;
}

bool AKIIsInterrupting(void) { return bus.isCD && (drive.request & drive.enable) != 0; }
static void _Interrupt(uint32_t bit,bool on) { if (on) drive.request |= bit; else drive.request &= ~bit;BUSPortsChanged(); }

static void _Schedule(void) {
    int64_t at = drive.commandAt;
    if (drive.sectorAt < at) at = drive.sectorAt;
    if (drive.changeAt < at) at = drive.changeAt;
    BUSSchedule(EVENT_CD,at);
}

// *******************************************************************************************
//
//                                          Replies
//
// *******************************************************************************************

static void _Receive(void) {                                                        // As many as there is room for
    bool isAny = false;
    while (drive.replyIn != drive.replyOut && drive.received != drive.receiveTo) {
        _Write8(drive.rings + drive.received++,drive.reply[drive.replyOut++ % sizeof(drive.reply)]);
        isAny = true;
    }
    if (isAny && drive.received == drive.receiveTo) _Interrupt(INT_REPLY,true);
}

static void _Reply(const uint8_t *data,int size) {
    uint8_t sum = 0xFF;
    if (sizeof(drive.reply) - (drive.replyIn - drive.replyOut) < (size_t)size + 1) return;
    for (int i = 0;i < size;i++) { sum -= data[i];drive.reply[drive.replyIn++ % sizeof(drive.reply)] = data[i]; }
    drive.reply[drive.replyIn++ % sizeof(drive.reply)] = sum;
    _Receive();
}
static void _ReplyStatus(uint8_t command,uint8_t status) { const uint8_t d[2] = { command,status };_Reply(d,2); }

static uint8_t _BCD(int n) { return n / 10 * 16 + n % 10; }
static int _FromBCD(uint8_t n) { return (n >> 4) * 10 + (n & 15); }
static void _MSF(int n,uint8_t *p) { p[0] = _BCD(n / 4500);p[1] = _BCD(n / 75 % 60);p[2] = _BCD(n % 75); }
static int _Sector(const uint8_t *p) { return (_FromBCD(p[0]) * 60 + _FromBCD(p[1])) * 75 + _FromBCD(p[2]) - CD_LEAD_IN; }

static uint8_t _Kind(int track) { return cdDisc.track[track].isAudio ? 0x01 : 0x41; } // Its control bits, and that this is a position

static void _Contents(void) {                                                       // The next line of what is on it
    const int n = drive.entry++ / 3 % (cdDisc.tracks + 3);                          // (A real disc has each three times)
    uint8_t d[15] = { 6,IS_READY };
    if (n < cdDisc.tracks) {
        d[3] = _Kind(n);d[5] = _BCD(cdDisc.track[n].number);
        _MSF(cdDisc.track[n].start + CD_LEAD_IN,d + 10);
    } else {
        const int last = cdDisc.tracks - 1;
        d[3] = _Kind((n == cdDisc.tracks) ? 0 : last);d[5] = 0xA0 + n - cdDisc.tracks;
        if (n == cdDisc.tracks) d[10] = _BCD(cdDisc.track[0].number);
        else if (n == cdDisc.tracks + 1) d[10] = _BCD(cdDisc.track[last].number);
        else _MSF(cdDisc.sectors + CD_LEAD_IN,d + 10);
    }
    _Reply(d,15);
}

static void _Position(uint8_t command) {
    uint8_t d[15] = { command,(cdDisc.tracks == 0) ? IS_WRONG : IS_READY };
    if (cdDisc.tracks != 0) {
        const int i = CDFind(drive.sector);
        const int into = drive.sector - cdDisc.track[i].start;
        d[1] |= (drive.state == PLAYING) ? IS_PLAYING : 0;
        d[3] = _Kind(i);d[4] = _BCD(cdDisc.track[i].number);d[5] = into >= 0;
        _MSF(abs(into),d + 6);_MSF(drive.sector + CD_LEAD_IN,d + 10);
    }
    _Reply(d,15);
}

// *******************************************************************************************
//
//                                          Commands
//
// *******************************************************************************************

static void _Stop(void) { drive.state = IDLE;drive.sectorAt = BUS_NEVER;CDStop(); }

static void _Play(const uint8_t *c) {
    _Stop();
    if (cdDisc.tracks == 0) { _ReplyStatus(c[0],IS_WRONG);return; }
    drive.isPaused = false;drive.count = drive.entry = 0;
    drive.time = bus.clock / ((c[8] & 0x40) ? 150 : 75);
    drive.sector = _Sector(c + 1);drive.end = _Sector(c + 4);drive.step = 1;
    if (c[7] & 0x80) drive.state = READING;
    else if (c[10] & 0x04) {
        drive.state = PLAYING;drive.time = bus.clock / 75;
        if (c[7] & 0x04) drive.step = 6;                                            // Wound on, or back
        if (c[7] & 0x08) drive.step = -6;
    } else drive.state = CONTENTS;
    if (drive.state != CONTENTS) CDStart(drive.sector,drive.step);
    drive.sectorAt = BUSTime() + SEEK_TIME;
    _ReplyStatus(c[0],IS_READY | (drive.state == PLAYING ? IS_PLAYING : 0));        // (The driver has to be told in this one that it is playing)
}

static void _Command(const uint8_t *c) {
    static const char name[] = "CHINON  O-658-2 24";                                // What the ones that were sold said
    switch (c[0] & 15) {
        case 1:     _Stop();_ReplyStatus(c[0],0);break;
        case 2:     drive.isPaused = true;_ReplyStatus(c[0],IS_READY | (drive.state == PLAYING ? IS_PLAYING : 0));break;
        case 3:     if (cdDisc.tracks == 0) { _ReplyStatus(c[0],IS_WRONG);break; }
                    drive.isPaused = false;
                    _ReplyStatus(c[0],IS_READY | (drive.state == PLAYING ? IS_PLAYING : 0));break;
        case 4:     _Play(c);break;
        case 5:     if (c[1] & 0x80) _ReplyStatus(c[0],c[1] & 1);break;             // The light
        case 6:     _Position(c[0]);break;
        case 7:     { uint8_t d[20] = { c[0],cdDisc.tracks != 0 ? IS_THERE : 0 };memcpy(d + 2,name,18);_Reply(d,20); }break;
    }
}

static void _Commands(void) {
    static const uint8_t sizes[16] = { 1,2,1,1,12,2,1,1,4,1,2,1,1,1,1,1 };
    drive.commandAt = BUS_NEVER;
    if (drive.sent != drive.sendTo) {
        uint8_t c[13];
        const int size = sizes[_Read8(drive.rings + 0x200 + drive.sent) & 15] + 1;
        if ((uint8_t)(drive.sendTo - drive.sent) >= size) {
            for (int i = 0;i < size;i++) c[i] = _Read8(drive.rings + 0x200 + (uint8_t)(drive.sent + i));
            drive.sent += size;
            _Command(c);
        } else drive.sent = drive.sendTo;                                           // (Not all of one)
    }
    if (drive.sent != drive.sendTo) drive.commandAt = BUSTime() + COMMAND_TIME; else _Interrupt(INT_SENT,true);
}

// *******************************************************************************************
//
//                                          Sectors
//
// *******************************************************************************************

static void _ReadOne(void) {
    if (drive.sector >= drive.end || drive.sector >= cdDisc.sectors) { _Stop();return; }
    if (!(drive.on & ON_SECTORS) || drive.places == 0) return;                      // It waits
    const uint8_t *data = CDNext();
    if (data == NULL) { drive.sectorAt = BUSTime() + MS;return; }
    int n = 15;
    while (!(drive.places & (1 << n))) n--;
    const uint32_t to = drive.sectors + n * 4096;
    uint8_t *p = cpu.writePage[(to >> 16) & 0xFF];
    if (p != NULL) {                                                                // (They are 64K, at a multiple of that)
        const uint16_t *from = (const uint16_t *)data;
        uint16_t *w = (uint16_t *)(p + (to & 0xF000));
        for (int i = 0;i < CD_SECTOR / 2;i++) w[i] = __builtin_bswap16(from[i]);
        w[0] = 0;w[1] = drive.count & 31;
    }
    CDTaken();
    drive.count++;drive.sector++;drive.places &= ~(1 << n);
    _Interrupt(INT_SECTOR,true);
}

static void _PlayOne(void) {
    if ((drive.step > 0) ? drive.sector > drive.end : drive.sector < drive.end) {
        _Stop();_ReplyStatus(4,0);                                                  // That was all
        return;
    }
    const uint8_t *data = CDNext();
    if (data == NULL) { drive.sectorAt = BUSTime() + MS;return; }
    if (music == NULL) music = calloc(RING,sizeof(music[0]));
    if (music != NULL && RING - (musicIn - musicOut) >= CD_SECTOR / 4 && cdDisc.track[CDFind(drive.sector)].isAudio) {
        const int16_t *s = (const int16_t *)data;
        for (int i = 0;i < CD_SECTOR / 4;i++) { music[(musicIn + i) % RING][0] = s[i * 2];music[(musicIn + i) % RING][1] = s[i * 2 + 1]; }
        __sync_synchronize();musicIn += CD_SECTOR / 4;
    }
    CDTaken();
    drive.sector += drive.step;
    if (drive.on & INT_SUBCODE) _Interrupt(INT_SUBCODE,true);
}

void AKIEvent(void) {
    const int64_t now = BUSTime();
    if (drive.commandAt <= now) _Commands();
    if (drive.changeAt <= now) { drive.changeAt = BUS_NEVER;if (cdDisc.tracks != 0) _ReplyStatus(10,IS_THERE); }
    if (drive.sectorAt <= now) {
        drive.sectorAt += drive.time;
        if (drive.sectorAt <= now) drive.sectorAt = now + drive.time;
        if (!drive.isPaused) switch (drive.state) {
            case CONTENTS:  _Contents();break;
            case READING:   _ReadOne();break;
            case PLAYING:   _PlayOne();break;
            default:        drive.sectorAt = BUS_NEVER;break;
        }
    }
    _Schedule();
}

void DRVChanged(void) {
    if (!bus.isCD) return;
    _Stop();
    _ReplyStatus(10,0);
    drive.changeAt = BUSTime() + CHANGE_TIME;
    _Schedule();
}

void DRVReset(void) {
    CDStop();
    memset(&drive,0,sizeof(drive));
    drive.commandAt = drive.sectorAt = drive.changeAt = BUS_NEVER;
    isMuted = false;musicOut = musicIn;
    BUSSchedule(EVENT_CD,BUS_NEVER);
}

// *******************************************************************************************
//
//                                          Registers
//
// *******************************************************************************************

static uint8_t _Part(uint32_t v,int reg) { return v >> ((3 - (reg & 3)) * 8); }
static void _SetPart(uint32_t *v,int reg,uint8_t d) { const int s = (3 - (reg & 3)) * 8;*v = (*v & ~(0xFFu << s)) | ((uint32_t)d << s); }

uint8_t DRVRead(int reg) {
    switch (reg & 0x3C) {
        case 0x04:  return _Part(drive.request,reg);
        case 0x08:  return _Part(drive.enable,reg);
        case 0x10:  return _Part(drive.sectors,reg);
        case 0x14:  return _Part(drive.rings,reg);
        case 0x18:  return (reg == 0x19) ? drive.sent : (reg == 0x1A) ? drive.received : 0;
        case 0x1C:  return (reg == 0x1D) ? drive.sendTo : (reg == 0x1F) ? drive.receiveTo : 0;
        case 0x20:  return (reg == 0x20) ? drive.places >> 8 : (reg == 0x21) ? drive.places : 0;
        case 0x24:  return _Part(drive.on,reg);
    }
    return 0;
}

void DRVWrite(int reg,uint8_t d) {
    switch (reg & 0x3C) {
        case 0x08:  _SetPart(&drive.enable,reg,d);BUSPortsChanged();break;
        case 0x10:  _SetPart(&drive.sectors,reg,d);drive.sectors &= 0xFF0000;break;
        case 0x14:  _SetPart(&drive.rings,reg,d);drive.rings &= 0xFFFC00;break;
        case 0x18:  if (reg == 0x18) _Interrupt(INT_SUBCODE,false);break;
        case 0x1C:
            if (reg == 0x1D) {
                drive.sendTo = d;_Interrupt(INT_SENT,false);
                if (drive.sent != d) { drive.commandAt = BUSTime() + COMMAND_TIME;_Schedule(); }
            }
            if (reg == 0x1F) { drive.receiveTo = d;_Interrupt(INT_REPLY,false);_Receive(); }
            break;
        case 0x20:
            if (reg == 0x20) drive.places |= d << 8;
            if (reg == 0x21) drive.places |= d;
            _Interrupt(INT_SECTOR | INT_LATE,false);break;
        case 0x24:
            _SetPart(&drive.on,reg,d);
            if (!(drive.on & ON_SECTORS)) drive.places = 0;
            break;
    }
}

/**
 * @brief      The CD is 44,100 samples a second, and the sound output may not be. Core 1 does this.
 */
void AKIMix(int16_t *stereo,int frames,int rate) {
    static uint32_t part = 0;
    static bool isGoing = false;
    if (music == NULL) return;
    uint32_t have = musicIn - musicOut;
    if (have > RING - 600) { musicOut += have - START_AT;have = START_AT; }         // (Run faster than it can be played)
    if (!isGoing && have < START_AT) return;
    isGoing = true;
    const uint32_t step = (uint32_t)(((uint64_t)44100 << 16) / rate);
    for (int i = 0;i < frames;i++) {
        if (musicIn - musicOut < 2) { isGoing = false;break; }
        const int16_t *a = music[musicOut % RING],*b = music[(musicOut + 1) % RING];
        for (int s = 0;s < 2 && !isMuted;s++) {
            const int v = stereo[i * 2 + s] + (a[s] + (((b[s] - a[s]) * (int)(part >> 1)) >> 15)) * 3 / 4;
            stereo[i * 2 + s] = (v > 32767) ? 32767 : (v < -32768) ? -32768 : v;
        }
        part += step;musicOut += part >> 16;part &= 0xFFFF;
    }
}
