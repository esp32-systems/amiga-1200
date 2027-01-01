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
#define FLP_NAME            (256)

void FLPReset(void);
uint8_t FLPReadSignals(void);                                                       // CIA A's port A, bits 2 to 5, off is 1
void FLPWriteSignals(uint8_t d);                                                    // CIA B's port B
void FLPLine(void);                                                                 // The end of each line
void FLPRun(int64_t now);                                                           // What has gone past the head by now
void FLPFrame(void);
void FLPStartWriting(void);                                                         // Paula's DMA is to write
void FLPStopWriting(void);
void FLPIndexHole(void);                                                            // One has gone past. The machine has this : it is a CIA's

//
//      What is in a drive : an ADF, an ADZ, or one in a ZIP. "games.zip#2" is the second disk in it. NULL or "" is none. Those
//      in ZIPs and ADZs are saved, if they are written to, as an ADF in /software/amiga-1200/saves, which is used instead after that.
//
bool FLPInsert(int drive,const char *name);
const char *FLPWhere(int drive);
bool FLPInsertData(int drive,uint8_t *data,uint32_t size,const char *name);         // A malloced one, which it keeps
bool FLPInsertPacked(int drive,uint8_t *data,uint32_t size,const char *name);       // The same, but it can be a ZIP or gzip
int FLPCountDisks(const char *name);                                                // In a ZIP, else 1. 0 : none, or not a disk
bool FLPNextDisk(int drive);                                                        // The next in the same ZIP, or the first again

void FLPSetDrives(int count);                                                       // At least (1 to 4), from the next reset
int FLPGetDrives(void);
void FLPSetSpeed(int times);                                                        // 1 as a real one's. Only while it reads by DMA
int FLPGetSpeed(void);
bool FLPIsBusy(void);                                                               // A motor is on
int FLPCylinder(int drive);
const uint8_t *FLPData(int drive);                                                  // What is in it, or NULL
