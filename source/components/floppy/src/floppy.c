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
#include <string.h>
#include <stdlib.h>
#include "floppy_module.h"
#include "amiga_module.h"
#include "paula_module.h"

//      (Phase 6 : there are no disks yet, only a drive with none in.)

static uint8_t signals = 0xFF;                                                      // CIA B's port B : all off
static int cylinder = 0;

uint8_t FLPReadSignals(void) {
    if (signals & 0x08) return 0x3C;                                                // DF0 isn't chosen
    return 0x3C & ~0x04 & ~((cylinder == 0) ? 0x10 : 0);                            // No disk : "changed" is on
}

void FLPWriteSignals(uint8_t d) {
    if (!(d & 0x08) && (signals & 1) && !(d & 1)) { if (d & 2) { if (cylinder > 0) cylinder--; } else if (cylinder < 83) cylinder++; }
    signals = d;
}
void FLPLine(void) { }
void FLPFrame(void) { }
void FLPEvent(void) { }
void FLPStartWriting(void) { }
void FLPStopWriting(void) { }
void FLPReset(void) { signals = 0xFF; }
bool FLPInsert(int drive,const char *name) { return false; }
const char *FLPWhere(int drive) { return ""; }
bool FLPInsertData(int drive,uint8_t *data,uint32_t size,const char *name) { return false; }
void FLPSetSpeed(int times) { }
bool FLPIsBusy(void) { return false; }
