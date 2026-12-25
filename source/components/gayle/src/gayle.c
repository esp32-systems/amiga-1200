// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gayle.c
//      Purpose :   Gayle : its identity, and the IDE hard drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      DA0000  IDE : the data, a word, then its registers 4 bytes apart (DA0006 error ... DA001E status)
//      DA101A  The other status, which doesn't clear the interrupt, and the control register
//      DA8000  Bit 7 : the drive's interrupt now       DA9000  Bit 7 : there has been one. Writing 0 clears it
//      DAA000  Bit 7 : it gets to the CPU (INT2)       DAB000  The PCMCIA card's voltage and speed : only kept
//
//      Words are the other way round from a PC's, so the first byte on the disk is the high byte.
//

#include <string.h>
#include "gayle_module.h"
#include "chipset_module.h"

enum { BUSY = 0x80,READY = 0x40,FAULT = 0x20,SEEKED = 0x10,WANTS = 0x08,FAILED = 0x01 }; // The status register's bits
enum { NOT_FOUND = 0x10,ABORTED = 0x04 };                                           // and the error register's
#define COMMAND_TIME        (350)                                                   // 100us, till a command begins
#define SECTOR_TIME         (120)                                                   // and between sectors
#define MOST_AT_ONCE        (16)                                                    // Sectors, for READ and WRITE MULTIPLE

typedef enum { DOING_NOTHING,DOING_READ,DOING_WRITE,DOING_IDENTIFY,DOING_COMMAND } DOING;

static struct {
    uint8_t error,feature,count,sector,low,high,select,status,command,control;
    DOING doing;
    uint32_t at,left;                                                               // The next sector, and how many there are to do
    int block,multiple;                                                             // How many each time it asks, and what MULTIPLE has
    int byte,size;                                                                  // How far through the buffer, and how full
    bool isInterrupting;                                                            // Its INTRQ
    uint8_t changed,enabled,config;                                                 // Gayle's
    uint8_t data[MOST_AT_ONCE * HDF_SECTOR];
} ide;

static int identityBit = 0;

static HARDFILE *_Selected(void) { return &hardFiles[(ide.select >> 4) & 1]; }
static bool _Any(void) { return hardFiles[0].isThere || hardFiles[1].isThere; }

// *******************************************************************************************
//
//                                         The interrupt
//
// *******************************************************************************************

bool GAYIsInterrupting(void) { return (ide.changed & ide.enabled & 0x80) != 0; }

static void _Interrupt(bool on) {
    if (on && !ide.isInterrupting && !(ide.control & 2)) { ide.changed |= 0x80;BUSPortsChanged(); }
    ide.isInterrupting = on;
}

// *******************************************************************************************
//
//                                         The commands
//
// *******************************************************************************************

static void _Finish(uint8_t error) {
    ide.doing = DOING_NOTHING;
    ide.error = error;
    ide.status = READY | SEEKED | (error ? FAILED : 0);
    _Interrupt(true);
}

static uint32_t _Address(void) {
    const HARDFILE *h = _Selected();
    if (ide.select & 0x40) return ((ide.select & 15) << 24) | (ide.high << 16) | (ide.low << 8) | ide.sector;
    if (ide.sector == 0 || ide.sector > h->sectors || (uint32_t)(ide.select & 15) >= h->heads) return UINT32_MAX;
    return (((ide.high << 8) | ide.low) * h->heads + (ide.select & 15)) * h->sectors + ide.sector - 1;
}

/**
 * @brief      The registers say which sector was the last.
 */
static void _SetAddress(uint32_t at) {
    const HARDFILE *h = _Selected();
    if (ide.select & 0x40) { ide.sector = at;ide.low = at >> 8;ide.high = at >> 16;ide.select = (ide.select & 0xF0) | ((at >> 24) & 15);return; }
    const uint32_t track = at / h->sectors,cylinder = track / h->heads;
    ide.sector = at % h->sectors + 1;ide.select = (ide.select & 0xF0) | (track % h->heads);
    ide.low = cylinder;ide.high = cylinder >> 8;
}

static void _SetText(int word,const char *text,int length) {                        // Two characters in each word, the first at the top
    for (int i = 0;i < length;i++) ide.data[word * 2 + (i ^ 1)] = (*text != '\0') ? *text++ : ' ';
}

static void _SetWord(int word,uint16_t d) { ide.data[word * 2] = d;ide.data[word * 2 + 1] = d >> 8; }

static void _Identify(void) {
    const HARDFILE *h = _Selected();
    memset(ide.data,0,HDF_SECTOR);
    _SetWord(0,0x0040);
    _SetWord(1,h->cylinders);_SetWord(3,h->heads);_SetWord(6,h->sectors);
    _SetWord(4,h->sectors * HDF_SECTOR);_SetWord(5,HDF_SECTOR);
    _SetText(10,(h == hardFiles) ? "AMIGA0" : "AMIGA1",20);_SetText(23,"1.0",8);_SetText(27,"HARD FILE",40);
    _SetWord(20,3);_SetWord(21,64);
    _SetWord(47,0x8000 | MOST_AT_ONCE);_SetWord(49,0x0200);_SetWord(51,0x0200);_SetWord(53,1);
    _SetWord(54,h->cylinders);_SetWord(55,h->heads);_SetWord(56,h->sectors);
    _SetWord(57,h->total);_SetWord(58,h->total >> 16);
    _SetWord(59,ide.multiple ? 0x100 | ide.multiple : 0);
    _SetWord(60,h->total);_SetWord(61,h->total >> 16);
}

/**
 * @brief      It wants its next sectors from the CPU, or has them for it.
 */
static void _Ask(void) {
    ide.block = ((ide.command == 0xC4 || ide.command == 0xC5) && ide.multiple != 0) ? ide.multiple : 1;
    if ((uint32_t)ide.block > ide.left) ide.block = ide.left;
    ide.byte = 0;ide.size = ide.block * HDF_SECTOR;
    ide.status = READY | SEEKED | WANTS;
}

/**
 * @brief      What a drive was doing has been done.
 */
void GAYEvent(void) {
    HARDFILE *h = _Selected();
    BUSSchedule(EVENT_DRIVE,BUS_NEVER);
    switch (ide.doing) {
        case DOING_READ:
            _Ask();
            for (int i = 0;i < ide.block;i++) if (!HDFRead(h,ide.at + i,ide.data + i * HDF_SECTOR)) { _SetAddress(ide.at + i);_Finish(NOT_FOUND);return; }
            _SetAddress(ide.at + ide.block - 1);
            ide.at += ide.block;ide.left -= ide.block;
            _Interrupt(true);
            break;
        case DOING_WRITE:                                                           // They have all come
            if (!HDFWrite(h,ide.at,ide.data,ide.block)) { _SetAddress(ide.at);_Finish(h->isProtected ? ABORTED : NOT_FOUND);return; }
            _SetAddress(ide.at + ide.block - 1);
            ide.at += ide.block;ide.left -= ide.block;
            if (ide.left == 0) _Finish(0); else { _Ask();_Interrupt(true); }
            break;
        case DOING_IDENTIFY:
            _Identify();ide.byte = 0;ide.size = HDF_SECTOR;ide.left = 0;
            ide.status = READY | SEEKED | WANTS;
            _Interrupt(true);
            break;
        case DOING_COMMAND: _Finish(ide.error);break;
        default:            break;
    }
}

static void _Start(DOING what,int time) { ide.doing = what;ide.status = BUSY;BUSSchedule(EVENT_DRIVE,BUSTime() + time); }

static void _Command(uint8_t c) {
    _Interrupt(false);
    if (!_Selected()->isThere || (ide.status & BUSY)) return;
    ide.command = c;ide.error = 0;
    switch (c) {
        case 0x20: case 0x21: case 0xC4:                                            // Read
        case 0x30: case 0x31: case 0xC5:                                            // Write
            ide.at = _Address();ide.left = (ide.count == 0) ? 256 : ide.count;
            if (ide.at >= _Selected()->total) { ide.error = NOT_FOUND;_Start(DOING_COMMAND,COMMAND_TIME);break; }
            if (c == 0xC4 || c < 0x30) _Start(DOING_READ,COMMAND_TIME);
            else { ide.doing = DOING_WRITE;_Ask(); }                                // (The first is asked for with no interrupt)
            break;
        case 0xEC:  _Start(DOING_IDENTIFY,COMMAND_TIME);break;
        case 0xC6:                                                                  // How many MULTIPLE does
            if (ide.count > MOST_AT_ONCE || (ide.count & (ide.count - 1))) ide.error = ABORTED; else ide.multiple = ide.count;
            _Start(DOING_COMMAND,COMMAND_TIME);break;
        case 0x90:  ide.error = 1;ide.status = READY | SEEKED;_Interrupt(true);break; // Test itself : 1 is all right
        case 0x40: case 0x41:                                                       // Check, and seek
        case 0x91:                                                                  // The size to use : it only has the one
        case 0xEF: case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE7:           // Features, standby and so on
            _Start(DOING_COMMAND,COMMAND_TIME);break;
        case 0xE5:  ide.count = 0xFF;_Start(DOING_COMMAND,COMMAND_TIME);break;      // It is awake
        default:
            if ((c & 0xF0) != 0x10 && (c & 0xF0) != 0x70) ide.error = ABORTED;      // Go to the start, and seek
            _Start(DOING_COMMAND,COMMAND_TIME);break;
    }
}

static void _ResetDrives(void) {
    ide.error = ide.count = ide.sector = 1;ide.low = ide.high = ide.select = 0;
    ide.status = READY | SEEKED;
    ide.doing = DOING_NOTHING;ide.multiple = 0;ide.byte = ide.size = 0;
    ide.isInterrupting = false;
    BUSSchedule(EVENT_DRIVE,BUS_NEVER);
}

/**
 * @brief      All of the buffer has gone by.
 */
static void _BufferDone(void) {
    ide.byte = ide.size = 0;
    if (ide.doing == DOING_WRITE) { _Start(DOING_WRITE,SECTOR_TIME);return; }
    if (ide.left != 0) { _Start(DOING_READ,SECTOR_TIME);return; }
    ide.status = READY | SEEKED;ide.doing = DOING_NOTHING;
}

static uint16_t _ReadData(void) {
    if (!(ide.status & WANTS) || ide.doing == DOING_WRITE) return 0xFFFF;
    const uint16_t d = (ide.data[ide.byte] << 8) | ide.data[ide.byte + 1];
    ide.byte += 2;
    if (ide.byte >= ide.size) _BufferDone();
    return d;
}

static void _WriteData(uint16_t d) {
    if (!(ide.status & WANTS) || ide.doing != DOING_WRITE) return;
    ide.data[ide.byte] = d >> 8;ide.data[ide.byte + 1] = d;
    ide.byte += 2;
    if (ide.byte >= ide.size) _BufferDone();
}

// *******************************************************************************************
//
//                                         The registers
//
// *******************************************************************************************

void GAYReset(void) {
    identityBit = 0;
    ide.changed = ide.enabled = ide.config = ide.control = 0;
    _ResetDrives();
    BUSPortsChanged();
}

void GAYUpdate(void) { for (int i = 0;i < HDF_DRIVES;i++) if (hardFiles[i].unsaved > 1) hardFiles[i].unsaved--; else HDFSync(&hardFiles[i]); }

static uint8_t _Read(uint32_t a) {
    if (a & 0x8000) switch ((a >> 12) & 3) {
        case 0:     return ide.isInterrupting ? 0x80 : 0;
        case 1:     return ide.changed;
        case 2:     return ide.enabled;
        default:    return ide.config;
    }
    if (a & 0x4000) return 0;
    if (!_Any()) return 0x7F;                                                       // Nothing holds the wires
    if (!_Selected()->isThere) return 0;
    switch ((a >> 2) & 7) {
        case 0:     return _ReadData() >> 8;
        case 1:     return ide.error;
        case 2:     return ide.count;
        case 3:     return ide.sector;
        case 4:     return ide.low;
        case 5:     return ide.high;
        case 6:     return ide.select | 0xA0;
        default:    if (!(a & 0x1000)) _Interrupt(false);
                    return ide.status;
    }
}

uint32_t GAYRead(uint32_t a,int size) {
    if ((a & 0xC01C) == 0 && size == 2 && _Selected()->isThere) return _ReadData();
    const uint8_t d = _Read(a);
    return (size == 1) ? d : (d << 8) | d;
}

void GAYWrite(uint32_t a,uint32_t d,int size) {
    if ((a & 0xC01C) == 0 && size == 2) { _WriteData(d);return; }
    if (size == 2) d >>= (a & 0x8000) ? 8 : 0;                                      // (Gayle's are on the high half)
    d &= 0xFF;
    if (a & 0x8000) {
        switch ((a >> 12) & 3) {
            case 1:     ide.changed &= d;break;
            case 2:     ide.enabled = d;break;
            case 3:     ide.config = d & 15;break;
        }
        BUSPortsChanged();
        return;
    }
    if ((a & 0x4000) || !_Any()) return;
    const int reg = (a >> 2) & 7;
    if (a & 0x1000) {                                                               // The control register
        if (reg != 6) return;
        if ((d & 4) && !(ide.control & 4)) _ResetDrives();
        ide.control = d;
        return;
    }
    if (reg != 7 && (ide.status & BUSY)) return;
    switch (reg) {
        case 1:     ide.feature = d;break;
        case 2:     ide.count = d;break;
        case 3:     ide.sector = d;break;
        case 4:     ide.low = d;break;
        case 5:     ide.high = d;break;
        case 6:     ide.select = d;break;
        case 7:     _Command(d);break;
    }
}

/**
 * @brief      At $DE1000 : a bit at a time in bit 7, from the top. An A1200's is $D0. A write starts it again.
 */
uint8_t GAYReadIdentity(uint32_t a) {
    if ((a & 0xF000) != 0x1000) return 0;
    const uint8_t d = ((0xD0 << identityBit) & 0x80) | 0x7F;
    identityBit = (identityBit + 1) & 7;
    return d;
}
void GAYWriteIdentity(uint32_t a) { if ((a & 0xF000) == 0x1000) identityBit = 0; }
