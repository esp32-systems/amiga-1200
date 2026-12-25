// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gayle_module.h
//      Purpose :   Gayle : its identity, and the IDE hard drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

#define HDF_DRIVES          (2)
#define HDF_SECTOR          (512)

void GAYReset(void);
uint32_t GAYRead(uint32_t a,int size);                                              // $DAxxxx
void GAYWrite(uint32_t a,uint32_t d,int size);
uint8_t GAYReadIdentity(uint32_t a);                                                // $DExxxx
void GAYWriteIdentity(uint32_t a);
void GAYEvent(void);                                                                // The drive has finished something
bool GAYIsInterrupting(void);
void GAYUpdate(void);                                                               // Each frame

//
//      The drives. One is a file on the storage, either all of a drive (it has a "RDSK" block), or one partition, which is
//      given a cylinder in front of it that says what it is.
//
typedef struct {
    int32_t file;                                                                   // Its handle, if it is there
    bool isThere,isProtected;
    char name[132];
    uint32_t cylinders,heads,sectors;                                               // What it says it has
    uint32_t total;                                                                 // Sectors, with those in front
    uint32_t inFront;                                                               // How many aren't in the file
    uint32_t inFile;                                                                // and how many are
    uint8_t *buffer;                                                                // BUFFER_SECTORS of them
    uint32_t bufferAt,bufferCount;                                                  // What is in it
    int unsaved;                                                                    // Frames till it is made sure of
} HARDFILE;

extern HARDFILE hardFiles[HDF_DRIVES];

bool HDFInsert(int drive,const char *name);                                         // NULL takes it out. For the next reset
const char *HDFWhere(int drive);                                                    // "" if there isn't one
bool HDFCreate(const char *name,int megabytes);                                     // An empty one
bool HDFRead(HARDFILE *h,uint32_t sector,uint8_t *data);
bool HDFWrite(HARDFILE *h,uint32_t sector,const uint8_t *data,uint32_t count);
void HDFSync(HARDFILE *h);
