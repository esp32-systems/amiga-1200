// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      alice_module.h
//      Purpose :   Alice : the beam, DMA, the copper and the blitter.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What makes the picture isn't kept here, but told to Lisa, with where in the line it changed. So the copper can
//      run ahead of the CPU, until it writes something that the CPU could notice.
//

#pragma once
#include "common_module.h"
#include "chipset_module.h"

#define DMA_MASTER          (0x0200)                                                // DMACON
#define DMA_BLITTERFIRST    (0x0400)
#define DMA_BITPLANES       (0x0100)
#define DMA_COPPER          (0x0080)
#define DMA_BLITTER         (0x0040)
#define DMA_SPRITES         (0x0020)
#define DMA_DISK            (0x0010)

typedef enum { COPPER_STOPPED,COPPER_RUNNING,COPPER_WAITING,COPPER_BLITTER } COPPERSTATE;

typedef struct {
    int line,lines;                                                                 // The beam, and how many this frame has
    bool isLong;                                                                    // A long frame
    uint16_t dmacon,fmode,beamcon;
    bool beamconSet;                                                                // It has been written, so says if it is PAL
    uint16_t bplcon0,ddfStart,ddfStop,diwStart,diwStop,diwHigh;
    bool diwHighSet;                                                                // It was written since the others
    int windowTop,windowBottom;
    bool inWindow;                                                                  // The line is in it
    uint32_t planePointer[8];
    int16_t modulo[2];
    uint32_t spritePointer[8];
    struct { int top,bottom;bool on,isTwice; } sprite[8];                           // isTwice : each line, if FMODE says so
    uint32_t copperList[2],copperPC;                                                // The copper
    COPPERSTATE copper;
    uint16_t copperMove,copperWait,copperMask;
    int copperAt;                                                                   // Where it has got to in this line
    bool copperDanger,copperSkip,copperPending;
    int copperJump;                                                                 // The list + 1 to go to when its DMA is on, or 0
    uint16_t copperRegister,copperData;                                             // Pending : a write the CPU could notice
    struct {                                                                        // The blitter
        uint16_t con0,con1,firstMask,lastMask,a,b,c,bShifted,bOld;
        uint32_t pointA,pointB,pointC,pointD;
        int16_t modA,modB,modC,modD;
        uint16_t height;
        bool busy,zero,isWaiting;                                                   // isWaiting : its DMA is off
        int width,lines;                                                            // What it is to do
    } blit;
} ALICE;

extern ALICE alice;

bool ALCInitialise(void);
void ALCReset(void);
int ALCStartFrame(void);                                                            // How many lines it has
void ALCStartLine(void);
void ALCEndLine(void);
uint16_t ALCRead(int reg);                                                          // The CPU's, any custom register
void ALCWrite(int reg,uint16_t d,int beam);                                         // beam : where in the line, 0 to 226

void ALCCopperEvent(void);
void ALCCopperStartLine(void);
void ALCCopperLine(void);                                                           // It can go on
void ALCCopperJump(int list);
bool ALCCopperCanRun(void);
void ALCBlitterEvent(void);                                                         // It has finished
void ALCBlitterCanRun(void);
int ALCTakenClocks(void);                                                           // By bitplanes and sprites, in a line of the picture
void ALCBlitterWrite(int reg,uint16_t d);
void ALCBlitArea(int width,int height);                                             // Do one now (blitter.c), for its tests
void ALCBlitLine(int length);

static inline bool ALCDMA(int which) { return (alice.dmacon & (DMA_MASTER | which)) == (DMA_MASTER | which); }
