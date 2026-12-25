// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      akiko_local.h
//      Purpose :   Akiko's own.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "akiko_module.h"
#include "storage_module.h"

#define CD_SECTOR           (2352)
#define CD_TRACKS           (99)
#define CD_LEAD_IN          (150)                                                   // Sector 0 is two seconds in

typedef struct {
    int number;
    bool isAudio;
    int size,offset;                                                                // Of a sector in the file, and the data's place in a whole one
    int file;                                                                       // Which of the files
    int start,pregap;                                                               // Sector it starts at, and those before it that are its own
    int32_t inFile;                                                                 // Where sector "start" is
} CDTRACK;

typedef struct {
    int tracks,sectors;                                                             // 0 : there is no disc
    CDTRACK track[CD_TRACKS];
} CDDISC;

extern CDDISC cdDisc;

int CDFind(int sector);                                                             // Which track (from 0) it is in
void CDStart(int sector,int step);                                                  // Read from here on
const uint8_t *CDNext(void);                                                        // The next whole one, or NULL if it isn't read yet
void CDTaken(void);                                                                 // Done with that
void CDStop(void);

void DRVReset(void);
void DRVChanged(void);                                                              // The disc
uint8_t DRVRead(int reg);
void DRVWrite(int reg,uint8_t d);
