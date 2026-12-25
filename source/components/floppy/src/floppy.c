// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      floppy.c
//      Purpose :   The floppy drives : signals, and disks as MFM.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A disk is kept as an ADF is, and the track under the head as the MFM the drive would give. It goes by a byte at a time.
//      What is written is made back into sectors, when the writing ends.
//

#include <string.h>
#include <stdlib.h>
#include "floppy_module.h"
#include "amiga_module.h"
#include "alice_module.h"
#include "paula_module.h"
#include "cia_module.h"

#define SECTORS             (11)
#define SECTOR_MFM          (1088)                                                  // Bytes, for a sector of 512
#define TRACK_DATA          (SECTORS * 512)
#define TRACK_MFM           (12668)                                                 // Once round, at 300 a minute
#define RAW_MFM             (16384)                                                 // At most, for a track in an extended ADF
#define CYLINDERS           (84)
#define DISK_SIZE           (80 * 2 * TRACK_DATA)
#define MAX_SIZE            (CYLINDERS * 2 * TRACK_DATA)
#define BYTE_TIME           (227)                                                   // Quarters of a colour clock, for a byte (16us)
#define READY_TIME          (AMI_CLOCK / 100)                                       // From the motor being on. (A real one can take 0.5s)

typedef struct {
    uint8_t *data;                                                                  // MAX_SIZE, or NULL
    uint32_t size;
    char name[FLP_NAME];
    int cylinder;
    bool motor,changed;                                                             // changed : since the last step
    int64_t motorSince;
    int idBit;
    int inserting;                                                                  // Frames till what is in it shows
    bool isDirty,isProtected,isExtended;                                            // isExtended : see _MakeRaw
    int dirtyFrames;
} DRIVE;

static DRIVE drive[FLP_DRIVES];
static uint8_t signals = 0xFF;                                                      // CIA B's port B : all off
static int driveCount = 1,wantedDrives = 1,speed = 1;

static uint8_t *track = NULL;                                                       // The MFM of
static int trackOf = -1;                                                            // this drive * 256 + cylinder * 2 + side
static int trackSize = TRACK_MFM;
static bool isRaw = false;                                                          // Its syncs may be anywhere, not on a byte
static uint32_t rawBits = 0;static int rawShift = 0;
static uint32_t chance = 1;                                                         // For where it is when a motor starts : the same each time
static int position = 0;                                                            // The byte under the head
static int64_t headTime = 0;                                                        // When it came, in quarters of a colour clock
static int wordBits = 0;                                                            // Bits of the word so far
static uint8_t *written = NULL;                                                     // What is being written
static int writtenSize = 0;
static int writingTo = -1;

void FLPSave(int n,const char *name,const uint8_t *data,uint32_t size);             // files.c

// *******************************************************************************************
//
//                                              MFM
//
// *******************************************************************************************

//
//      Each data bit has a clock bit before it, 1 if the data bits either side are both 0.
//
static inline uint32_t _Clocks(uint32_t d,uint32_t before) {
    d &= 0x55555555;
    return d | (~((d << 1) | (d >> 1) | (before << 31)) & 0xAAAAAAAA);
}

static uint8_t *_Put(uint8_t *p,uint32_t v) {                                       // A long, with its clocks
    v = _Clocks(v,p[-1] & 1);
    p[0] = v >> 24;p[1] = v >> 16;p[2] = v >> 8;p[3] = v;
    return p + 4;
}

static uint32_t _Long(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static uint32_t _Sum(const uint8_t *p,int longs) { uint32_t s = 0;while (longs-- > 0) { s ^= _Long(p);p += 4; }return s & 0x55555555; }

/**
 * @brief      A track as the drive sees it : 11 sectors, then a gap.
 */
static void _MakeTrack(const uint8_t *data,int number) {
    memset(track,0xAA,TRACK_MFM + 4);
    uint8_t *p = track + 4;
    for (int s = 0;s < SECTORS;s++) {
        const uint8_t *d = data + s * 512;
        p[-1] = (p == track + 4) ? 0xAA : p[-1];
        p = _Put(p,0);                                                              // 2 zero bytes,
        p[0] = 0x44;p[1] = 0x89;p[2] = 0x44;p[3] = 0x89;p += 4;                     // the sync, twice,
        uint8_t *const header = p;
        const uint32_t info = 0xFF000000 | (number << 16) | (s << 8) | (SECTORS - s);
        p = _Put(p,info >> 1);p = _Put(p,info);                                     // which it is,
        for (int i = 0;i < 8;i++) p = _Put(p,0);                                    // a label no one uses,
        const uint32_t headerSum = _Sum(header,10);
        p = _Put(p,0);p = _Put(p,headerSum);                                        // (The sum has only even bits.)
        uint8_t *const sum = p,*q = p + 8;
        q[-1] = 0;
        for (int half = 1;half >= 0;half--) for (int i = 0;i < 512;i += 4) {        // and the data : odd bits, then even
            q[-1] = (i == 0 && half == 1) ? 0 : q[-1];
            q = _Put(q,_Long(d + i) >> half);
        }
        const uint32_t dataSum = _Sum(sum + 8,256);
        _Put(_Put(sum,0),dataSum);
        sum[8] = (sum[8] & 0x7F) | ((!(sum[7] & 1) && !(sum[8] & 0x40)) ? 0x80 : 0); // The clock after the sum
        p = q;
    }
    p[0] = (p[-1] & 1) ? 0x2A : 0xAA;
}

/**
 * @brief      A track of an extended ADF, for games with their own kind. Each has a list of its tracks, then their data.
 *
 *             "UAE--ADF" : 160 of a sync word and a length. With no sync it is ordinary sectors, or else MFM, after the sync.
 *             "UAE-1ADF" : how many, then 12 bytes for each : its kind (1 is MFM), its length, and how many bits of that are used.
 */
static void _MakeRaw(const DRIVE *d,int number) {
    const uint8_t *p = d->data;
    const bool isNew = memcmp(p,"UAE-1ADF",8) == 0;
    const int count = isNew ? (p[10] << 8) | p[11] : 160,each = isNew ? 12 : 4,list = isNew ? 12 : 8;
    uint32_t at = list + count * each,length = 0,used = 0;
    int sync = 0;
    bool isMFM = false;
    memset(track,0xAA,TRACK_MFM + 4);trackSize = TRACK_MFM;
    if (number >= count || at > d->size) return;
    for (int i = 0;i <= number;i++) {
        const uint8_t *e = p + list + i * each;
        at += length;
        if (isNew) { isMFM = e[3] == 1;length = _Long(e + 4);used = (_Long(e + 8) + 7) / 8; }
        else { sync = (e[0] << 8) | e[1];isMFM = sync != 0;length = used = (e[2] << 8) | e[3]; }
        if (length > d->size || at > d->size - length) return;                      // (It is cut short, or damaged.)
    }
    if (!isMFM) { if (length >= TRACK_DATA) _MakeTrack(p + at,number);return; }
    if (used > length || used == 0) used = length;
    if (used > RAW_MFM - 2) used = RAW_MFM - 2;
    if (used < 16) return;                                                          // Nothing is on it
    uint8_t *to = track;
    if (!isNew) { *to++ = sync >> 8;*to++ = sync; }
    memcpy(to,p + at,used);
    trackSize = to - track + used;isRaw = true;
}

/**
 * @brief      Sectors, from MFM that has been written. Returns how many were good.
 */
static int _ReadSectors(const uint8_t *p,int size,uint8_t *data,int number) {
    int good = 0,shift = 0;
    uint32_t v = 0;
    #define BYTE(i)     ((uint8_t)(((p[i] << 8 | p[(i) + 1]) >> (8 - shift))))
    #define LONG(i)     (((uint32_t)BYTE(i) << 24) | (BYTE((i) + 1) << 16) | (BYTE((i) + 2) << 8) | BYTE((i) + 3))
    for (int bit = 0;bit < size * 8;bit++) {
        v = (v << 1) | ((p[bit >> 3] >> (7 - (bit & 7))) & 1);
        if (v != 0x44894489) continue;
        const int at = (bit + 1) >> 3;
        shift = (bit + 1) & 7;
        if (at + SECTOR_MFM - 8 + 1 > size) break;
        const uint32_t info = ((LONG(at) & 0x55555555) << 1) | (LONG(at + 4) & 0x55555555);
        uint32_t sum = 0;
        for (int i = 0;i < 40;i += 4) sum ^= LONG(at + i);
        if ((sum & 0x55555555) != (LONG(at + 44) & 0x55555555)) continue;
        const int sector = (info >> 8) & 0xFF;
        if (sector >= SECTORS || ((info >> 16) & 0xFF) != (uint32_t)number) continue;
        sum = 0;
        for (int i = 0;i < 1024;i += 4) sum ^= LONG(at + 56 + i);
        if ((sum & 0x55555555) != (LONG(at + 52) & 0x55555555)) continue;
        uint8_t *d = data + sector * 512;
        for (int i = 0;i < 512;i += 4) {
            const uint32_t l = ((LONG(at + 56 + i) & 0x55555555) << 1) | (LONG(at + 568 + i) & 0x55555555);
            d[i] = l >> 24;d[i + 1] = l >> 16;d[i + 2] = l >> 8;d[i + 3] = l;
        }
        good++;
    }
    return good;
}

// *******************************************************************************************
//
//                                          Signals
//
//      CIA B's port B : 0 STEP, 1 DIR, 2 SIDE, 3 to 6 SEL0 to 3, 7 MTR. All are on when 0.
//
// *******************************************************************************************

static inline bool _IsChosen(int n) { return !(signals & (8 << n)); }
static inline int _Side(void) { return (signals & 4) ? 0 : 1; }
static inline bool _HasDisk(const DRIVE *d) { return d->data != NULL && d->inserting == 0; }

static int _Chosen(void) {                                                          // The first that is, or -1
    for (int n = 0;n < driveCount;n++) if (_IsChosen(n)) return n;
    return -1;
}

uint8_t FLPReadSignals(void) {
    uint8_t off = 0x3C;                                                             // 2 CHNG, 3 WPRO, 4 TK0, 5 RDY : on when 0
    for (int n = 0;n < driveCount;n++) if (_IsChosen(n)) {
        const DRIVE *d = &drive[n];
        if (d->changed || !_HasDisk(d)) off &= ~0x04;
        if (!_HasDisk(d) || d->isProtected) off &= ~0x08;
        if (d->cylinder == 0) off &= ~0x10;
        if (d->motor) { if (_HasDisk(d) && AMITime() - d->motorSince >= READY_TIME) off &= ~0x20; }
        else off &= ~0x20;                                                          // With it off, what it is : all 1s, which are on
    }
    return off;
}

void FLPWriteSignals(uint8_t to) {
    FLPRun(AMITime());
    const uint8_t was = signals;
    signals = to;
    for (int n = 0;n < driveCount;n++) {
        DRIVE *d = &drive[n];
        if ((was & (8 << n)) && _IsChosen(n)) {                                     // The motor is as it is when it is chosen :
            const bool on = !(to & was & 0x80);                                     // (if that changes it too, it is on if it was)
            if (on && !d->motor) {
                d->motorSince = AMITime();
                chance = chance * 1103515245 + 12345;                               // Stopping and starting, it is never where it was. If it
                position = (position + (chance >> 16) % trackSize) % trackSize;     // is, or always so far on, a loader's tries can keep time
            }                                                                       // with the disk and all miss the hole. (Brides of Dracula
            d->motor = on;                                                          // did, for 20 seconds on one track.)
        }
        if (_IsChosen(n) && !(was & 1) && (to & 1)) {                               // It steps as the signal goes off
            if (to & 2) { if (d->cylinder > 0) d->cylinder--; } else if (d->cylinder < CYLINDERS - 1) d->cylinder++;
            if (_HasDisk(d)) d->changed = false;
        }
    }
}

// *******************************************************************************************
//
//                                      What goes past the head
//
// *******************************************************************************************

static void _FindTrack(int n) {
    const int cylinder = drive[n].cylinder,wanted = n * 256 + cylinder * 2 + _Side();
    if (wanted == trackOf) return;
    trackOf = wanted;trackSize = TRACK_MFM;isRaw = false;rawShift = 0;
    if (drive[n].isExtended) _MakeRaw(&drive[n],wanted & 0xFF);
    else _MakeTrack(drive[n].data + (wanted & 0xFF) * TRACK_DATA,wanted & 0xFF);
}

static void _Byte(uint8_t b) {
    paula.disk.word = (paula.disk.word << 8) | b;
    paula.disk.isByte = true;paula.disk.byte = b;
    wordBits += 8;
    if (paula.disk.word == paula.disk.sync) {
        PAUSetRequest(INT_DSKSYN);
        if (paula.adkcon & 0x0400) {                                                // Words are from here, and the DMA can start
            const bool wasSynced = paula.disk.isSynced;
            paula.disk.isSynced = true;
            if (!wasSynced || wordBits != 16) { wordBits = 0;return; }
        }
    }
    if (wordBits >= 16) { wordBits = 0;PAUDiskWord(paula.disk.word); }
}

//
//      A raw track's syncs can be between two bytes. What comes after one is lined up with it, as Paula does.
//
static void _RawByte(uint8_t b) {
    rawBits = (rawBits << 8) | b;
    for (int s = 0;s < 8;s++) {
        if (s != rawShift && ((rawBits >> s) & 0xFFFF) == paula.disk.sync && (paula.adkcon & 0x0400)) {
            rawShift = s;
            paula.disk.word = (paula.disk.word & 0xFF00) | ((rawBits >> (s + 8)) & 0xFF);
            break;
        }
    }
    _Byte(rawBits >> rawShift);
}

/**
 * @brief      Let the disk turn, up to a time. While its DMA is on it can be made to go quicker.
 */
void KEEPINRAM(FLPRun)(int64_t now) {
    now *= 4;
    const int n = _Chosen();
    if (n < 0 || !drive[n].motor || track == NULL) {                                // Nothing is read, but it goes on turning
        const int64_t bytes = (now > headTime) ? (now - headTime) / BYTE_TIME : 0;
        position = (position + bytes) % trackSize;headTime += bytes * BYTE_TIME;
        if (now < headTime) headTime = now;
        return;
    }
    if (now - headTime > BYTE_TIME * 4000) headTime = now - BYTE_TIME * 4000;
    const bool hasDisk = _HasDisk(&drive[n]);
    if (hasDisk) _FindTrack(n);
    while (now - headTime >= BYTE_TIME) {
        headTime += BYTE_TIME;
        const bool isDMA = paula.disk.isOn && ALCDMA(DMA_DISK);
        for (int times = isDMA ? speed : 1;times > 0;times--) {
            if (isDMA && paula.disk.isWriting) {
                if ((position & 1) == 0) {                                          // A word each two bytes
                    const uint16_t d = PAUDiskWriteWord();
                    if (writtenSize < TRACK_MFM * 2 - 2) { written[writtenSize++] = d >> 8;written[writtenSize++] = d; }
                    if (!paula.disk.isOn) { FLPStopWriting();PAUSetRequest(INT_DSKBLK); }
                }
            } else if (hasDisk) { if (isRaw) _RawByte(track[position]); else _Byte(track[position]); }
            if (++position >= trackSize) {
                position = 0;
                if (hasDisk) CIAFlag(&cia2,4);                                      // The index hole
            }
            if (isDMA && !paula.disk.isOn) break;
        }
    }
}

void KEEPINRAM(FLPLine)(void) { FLPRun(amiga.lineStart + AMI_LINE); }

void FLPStartWriting(void) {
    const int n = _Chosen();
    writtenSize = 0;
    writingTo = (n >= 0 && _HasDisk(&drive[n]) && !drive[n].isProtected) ? n * 256 + drive[n].cylinder * 2 + _Side() : -1;
}

/**
 * @brief      It has all been written : keep the sectors that are in it.
 */
void FLPStopWriting(void) {
    if (writingTo >= 0 && writtenSize > 0) {
        DRIVE *d = &drive[writingTo >> 8];
        const int t = writingTo & 0xFF;
        memset(written + writtenSize,0,2);
        const int good = (d->data == NULL) ? 0 : _ReadSectors(written,writtenSize,d->data + t * TRACK_DATA,t);
        if (good > 0) {
            d->isDirty = true;d->dirtyFrames = 0;trackOf = -1;
            if ((uint32_t)(t + 1) * TRACK_DATA > d->size) d->size = (t + 1) * TRACK_DATA;
        } else LOG("Nothing that an ADF can keep was written on track %d",t);
    }
    writingTo = -1;writtenSize = 0;
}

/**
 * @brief      Each frame : disks going in, and saving those written to, once the motor has been off for a while.
 */
void FLPFrame(void) {
    for (int n = 0;n < FLP_DRIVES;n++) {
        DRIVE *d = &drive[n];
        if (d->inserting > 0) d->inserting--;
        if (d->isDirty && !d->motor && ++d->dirtyFrames > 25) { d->isDirty = false;FLPSave(n,d->name,d->data,d->size); }
    }
}

// *******************************************************************************************
//
//                                          Disks
//
// *******************************************************************************************

/**
 * @brief      Put in an ADF that has been read into memory, or none.
 */
bool FLPInsertData(int n,uint8_t *data,uint32_t size,const char *name) {
    if (n < 0 || n >= FLP_DRIVES) { free(data);return false; }
    if (track == NULL) {
        track = malloc(RAW_MFM + 16);written = malloc(TRACK_MFM * 2 + 16);
        if (track == NULL || written == NULL) { free(data);return false; }
    }
    DRIVE *d = &drive[n];
    const bool isExtended = data != NULL && size > 2000 && (memcmp(data,"UAE--ADF",8) == 0 || memcmp(data,"UAE-1ADF",8) == 0);
    if (data != NULL && (size < TRACK_DATA || size > (isExtended ? 0x400000 : 0x200000))) { free(data);return false; }
    if (d->isDirty) FLPSave(n,d->name,d->data,d->size);
    if (data != NULL && size != MAX_SIZE && !isExtended) {                                       // Room for every track
        uint8_t *all = realloc(data,MAX_SIZE);
        if (all == NULL) { free(data);return false; }
        data = all;
        if (size < MAX_SIZE) memset(data + size,0,MAX_SIZE - size); else size = MAX_SIZE;
    }
    free(d->data);
    d->isExtended = d->isProtected = isExtended;                                    // (They are only read.)
    d->data = data;d->size = isExtended ? size : (size < DISK_SIZE) ? DISK_SIZE : size / TRACK_DATA * TRACK_DATA;
    d->isDirty = false;d->changed = true;d->inserting = 25;                         // (So that a change is always noticed)
    snprintf(d->name,sizeof(d->name),"%s",(data == NULL || name == NULL) ? "" : name);
    if (trackOf >> 8 == n) trackOf = -1;
    return true;
}

const char *FLPWhere(int n) { return (n < 0 || n >= FLP_DRIVES) ? "" : drive[n].name; }
int FLPCylinder(int n) { return drive[n].cylinder; }
const uint8_t *FLPData(int n) { return drive[n].data; }

void FLPReset(void) {
    signals = 0xFF;driveCount = wantedDrives;                                       // Those with a disk in are there too
    for (int n = 0;n < FLP_DRIVES;n++) if (drive[n].data != NULL && n >= driveCount) driveCount = n + 1;
    chance = 1;
    for (int n = 0;n < FLP_DRIVES;n++) { drive[n].motor = false;drive[n].changed = drive[n].data == NULL;if (drive[n].inserting > 1) drive[n].inserting = 1; }
    wordBits = 0;headTime = 0;
}

void FLPSetDrives(int count) { wantedDrives = (count < 1) ? 1 : (count > FLP_DRIVES) ? FLP_DRIVES : count; }
int FLPGetDrives(void) { return wantedDrives; }
void FLPSetSpeed(int times) { speed = (times < 1) ? 1 : (times > 16) ? 16 : times; }
int FLPGetSpeed(void) { return speed; }
bool FLPIsBusy(void) { for (int n = 0;n < driveCount;n++) if (drive[n].motor) return true;return false; }
