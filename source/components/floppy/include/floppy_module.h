// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      floppy_module.h
//      Purpose :   The floppy drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

#define FLP_DRIVES          (4)

void FLPReset(void);
uint8_t FLPReadSignals(void);                                                       // CIA A's port A, bits 2 to 5, off is 1
void FLPWriteSignals(uint8_t d);                                                    // CIA B's port B
void FLPLine(void);
void FLPFrame(void);
void FLPEvent(void);
void FLPStartWriting(void);                                                         // Paula's DMA is to write
void FLPStopWriting(void);

bool FLPInsert(int drive,const char *name);                                         // An ADF, ADZ or ZIP. NULL or "" for none
const char *FLPWhere(int drive);                                                    // What is in it
bool FLPInsertData(int drive,uint8_t *data,uint32_t size,const char *name);         // An ADF in memory (malloced), which it keeps
void FLPSetSpeed(int times);                                                        // 1 as a real one's
bool FLPIsBusy(void);                                                               // A motor is on
