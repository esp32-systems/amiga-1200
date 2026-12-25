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
//      The chips, time and events are joined by chipset_module.h. The 68020 does 4 cycles in each colour clock. An A500's 68000
//      does 2, but its time is counted in the 68020's.
//

#pragma once
#include "common_module.h"
#include "chipset_module.h"
#include "cpu_module.h"

#define AMI_CPU_CYCLES      (4)                                                     // 68020 cycles in one
#define AMI_ROM_SIZE        (0x80000)
#define AMI_OLD_CHIP        (0x80000)                                               // An A500 : its chip RAM, or twice that,
#define AMI_OLD_SLOW        (0x80000)                                               // and what is in its trapdoor

typedef struct {
    uint8_t *extra;                                                                 // A CD32's other ROM
    uint8_t *rom,*fast,*slow;                                                       // Words in the host's order
    uint32_t chipSize;
    uint32_t fastSize;                                                              // 0, or up to 8MB
    int64_t cpuTime;                                                                // In CPU cycles : before the run it is in
    int64_t runsTo;                                                                 // The CPU is running, up to here (or 0)
    uint32_t frames;
    bool overlay;                                                                   // The ROM is at 0
} AMIMACHINE;

extern AMIMACHINE amiga;

bool AMIInitialise(void);                                                           // Take its memory. false : there isn't enough
bool AMISetROM(const uint8_t *rom,uint32_t romSize);                                // As in its file : 512K or 256K, or a CD32's 1MB. false : it isn't one. Then reset
int AMIGetModel(void);                                                              // What it is to be, 1200, 500, or 32 for a CD32
void AMISetModel(int model);                                                        // From the next cold reset, which needs its ROM first
uint32_t AMIGetFast(void);                                                          // What it is to be
bool AMISetFast(uint32_t size);                                                     // From the next reset
int AMIGetChip(void);                                                               // An A500's chip RAM, in K : 512 or 1024
bool AMIGetNTSC(void);
void AMISetNTSC(bool on);                                                           // From the next cold reset
void AMISetChip(int kilobytes);                                                     // From the next cold reset
void AMIReset(bool isCold);
void AMIRunFrame(bool draw);
void AMISetOverlay(bool on);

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
void CTRClock(uint8_t pins);                                                        // Those bits have been written, for a CD32's pad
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
