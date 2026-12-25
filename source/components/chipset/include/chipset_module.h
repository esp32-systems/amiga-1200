// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      chipset_module.h
//      Purpose :   What the Amiga's chips share : the clock, chip RAM, and asking to be called.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Alice, Lisa, Paula and Gayle are one set, joined by one bus. This is that bus, so that none of them has to know the
//      machine. There is no code here : each function has to be in the machine that they are in (components/amiga).
//
//      Time is in colour clocks (cck), 3.546895MHz for PAL, since it started.
//

#pragma once
#include "common_module.h"

#define BUS_PAL_CLOCK       (3546895)                                               // Colour clocks a second
#define BUS_NTSC_CLOCK      (3579545)
#define BUS_CLOCK           (bus.clock)
#define BUS_LINE            (bus.length)                                            // This line : 227, but NTSC's are 228 in turn
#define BUS_LINES           (bus.isSixty ? 263 : 313)                               // A long frame's
#define BUS_CHIP_SIZE       (0x200000)
#define BUS_NEVER           (INT64_MAX)

typedef enum { EVENT_LINE,EVENT_COPPER,EVENT_BLITTER,EVENT_CIA,EVENT_KEYBOARD,EVENT_INTERRUPT,EVENT_DRIVE,EVENT_CD,EVENT_COUNT } BUSEVENT;

typedef struct {
    uint8_t *chip;                                                                  // Chip RAM : words in the host's order
    int64_t due[EVENT_COUNT];                                                       // When each is next to be done
    int64_t lineStart;                                                              // When the present line began
    int clock;                                                                      // Colour clocks a second
    int length;                                                                     // and in the present line
    bool isNTSC;                                                                    // The clock, and what it starts as
    bool isSixty;                                                                   // NTSC's lines and frames : the later chips can change it
    bool isOld;                                                                     // An A500's chips, and not an A1200's
    bool isCD;                                                                      // A CD32 : an A1200's chips, with Akiko and no Gayle
    bool isBigAgnus;                                                                // An A500's later Agnus, for 1MB of chip RAM
    uint32_t mask;                                                                  // What an address for the chips can be, and even
    uint16_t high;                                                                  // The bits there are in the top half of an address
} CHIPSET;

extern CHIPSET bus;

static inline uint16_t BUSChip16(uint32_t a) { return *(uint16_t *)(bus.chip + (a & bus.mask)); }
static inline void BUSSetChip16(uint32_t a,uint16_t d) { *(uint16_t *)(bus.chip + (a & bus.mask)) = d; }

void BUSSchedule(BUSEVENT event,int64_t at);                                        // Its chip's ...Event() is called then
int64_t BUSTime(void);                                                              // Now
int BUSBeam(void);                                                                  // Colour clocks into the line, 0 to 226
void BUSSetCosts(void);                                                             // How busy chip RAM is has changed
void BUSHoldIRQ(void);                                                              // From a write that may let one through : not just yet
void BUSSetIRQ(int level);                                                          // The CPU's interrupt level, 0 to 7
void BUSPortsChanged(void);                                                         // INT2 : a CIA's or Gayle's is on, or off

//
//      The sockets on the back, read by way of Alice and Paula.
//
uint16_t CTRReadPort(int port);                                                     // JOYxDAT
uint16_t CTRReadPot(void);                                                          // POTGOR
void CTRWritePot(uint16_t d);
void CTRTestCounters(uint16_t d);                                                   // JOYTEST
