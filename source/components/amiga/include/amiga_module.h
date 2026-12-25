// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      amiga_module.h
//      Purpose :   The Amiga itself : memory, time, events and frames.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Time is in colour clocks (cck), 3.546895MHz, since it started. The 68020 does 4 cycles in each.
//

#pragma once
#include "common_module.h"
#include "cpu_module.h"

#define AMI_CLOCK           (3546895)                                               // Colour clocks a second (PAL)
#define AMI_CPU_CYCLES      (4)                                                     // 68020 cycles in one
#define AMI_LINE            (227)                                                   // One line
#define AMI_LINES           (313)                                                   // A long frame's
#define AMI_CHIP_SIZE       (0x200000)
#define AMI_ROM_SIZE        (0x80000)
#define AMI_NEVER           (INT64_MAX)

typedef enum { EVENT_LINE,EVENT_COPPER,EVENT_BLITTER,EVENT_CIA,EVENT_KEYBOARD,EVENT_INTERRUPT,EVENT_DRIVE,EVENT_COUNT } AMIEVENT;

typedef struct {
    uint8_t *chip,*rom,*fast;                                                       // Words in the host's order
    uint32_t fastSize;                                                              // 0, or up to 8MB
    int64_t cpuTime;                                                                // In CPU cycles : before the run it is in
    int64_t due[EVENT_COUNT];                                                       // When each is next to be done
    int64_t runsTo;                                                                 // The CPU is running, up to here (or 0)
    int64_t lineStart;                                                              // When the present line began
    uint32_t frames;
    bool overlay;                                                                   // The ROM is at 0
} AMIMACHINE;

extern AMIMACHINE amiga;

bool AMIInitialise(const uint8_t *rom,uint32_t romSize);                            // The ROM's bytes, as they are in its file
bool AMISetROM(const uint8_t *rom,uint32_t romSize);                                // 512K or 256K. false : it isn't one
uint32_t AMIGetFast(void);                                                          // What it is to be
bool AMISetFast(uint32_t size);                                                     // From the next reset
void AMIReset(bool isCold);
void AMIRunFrame(bool draw);
void AMISchedule(AMIEVENT event,int64_t at);
int64_t AMITime(void);                                                              // Now
int AMIBeam(void);                                                                  // Colour clocks into the line, 0 to 226
void AMISetBus(void);                                                               // How busy chip RAM is has changed
void AMISetOverlay(bool on);
void AMIPortsChanged(void);                                                         // INT2 : the CIA, or Gayle

static inline uint16_t AMIChip16(uint32_t a) { return *(uint16_t *)(amiga.chip + (a & (AMI_CHIP_SIZE - 2))); }
static inline void AMISetChip16(uint32_t a,uint16_t d) { *(uint16_t *)(amiga.chip + (a & (AMI_CHIP_SIZE - 2))) = d; }

//
//      The keyboard and controls.
//
void KEYReset(void);
void KEYEvent(void);
void KEYPress(uint8_t code,bool isDown);                                            // An Amiga key code, $00-$7F
void KEYPressUSB(uint8_t usbCode,bool isDown);
void KEYHandshake(bool isOutput);                                                   // The CIA's serial pin
void KEYType(const char *text);
bool KEYIsTyping(void);
void CTRFrame(void);
void CTRMoveMouse(int dx,int dy);
void CTRSetButtons(int port,int buttons);                                           // 1 left or fire, 2 right, 4 middle
void CTRSetJoystick(int port,int bits);                                             // 1 up 2 down 4 left 8 right 16 fire 32 second
uint16_t CTRReadPort(int port);                                                     // JOYxDAT
uint16_t CTRReadPot(void);                                                          // POTGOR
void CTRWritePot(uint16_t d);
void CTRTestCounters(uint16_t d);                                                   // JOYTEST
uint8_t CTRFire(void);                                                              // Bits 6 and 7 of the CIA's port A

//
//      The frame loop, against the clock.
//
typedef struct {
    uint32_t frames,drawn;
    uint64_t busy;                                                                  // Microseconds spent running it
    int outOfStep;                                                                  // From the display, in us. -1 : not in step
} AMISTATISTICS;
#define AMI_MAX_SPEED       (16)
bool AMIUpdate(void);                                                               // Run a frame, if it is time
void AMISetSpeed(int times);                                                        // 0 flat out
int AMIGetSpeed(void);
void AMISetTurbo(int times);                                                        // The CPU's speed only, 1 to 8
int AMIGetTurbo(void);
void AMIPause(bool on);
bool AMIIsPaused(void);
void AMIRunFrames(uint32_t frames);
uint32_t AMIFramesLeft(void);
void AMIDrawNextFrame(void);
AMISTATISTICS *AMIGetStatistics(void);
