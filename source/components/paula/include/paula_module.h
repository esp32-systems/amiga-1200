// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      paula_module.h
//      Purpose :   Paula : interrupts, sound, the disk and the serial port.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"
#include "chipset_module.h"

enum { INT_TBE,INT_DSKBLK,INT_SOFT,INT_PORTS,INT_COPER,INT_VERTB,INT_BLIT,INT_AUD0,INT_AUD1,INT_AUD2,INT_AUD3,INT_RBF,INT_DSKSYN,INT_EXTER };

typedef struct {
    uint16_t intena,intreq,adkcon;
    uint16_t lines;                                                                 // Those that are held on, by a CIA or Gayle
    int64_t serialAt;                                                               // When what is being sent has gone
    uint16_t serialPeriod;
    struct {                                                                        // The disk's DMA
        uint32_t pointer;
        uint16_t length,lastLength,sync,word;
        int bits;
        bool isOn,isWriting,isSynced,isByte;
        uint8_t byte;
    } disk;
} PAULA;

extern PAULA paula;

void PAUReset(void);
uint16_t PAURead(int reg);
void PAUWrite(int reg,uint16_t d);
void PAUSetRequest(int interrupt);
void PAUInterruptEvent(void);                                                       // The CPU sees one
void PAUSetLine(int interrupt,bool on);
void PAUChangedDMA(uint16_t was);
void PAULine(void);                                                                 // The end of each line
void PAUSetFilter(bool on);
uint16_t PAUDiskWriteWord(void);                                                    // The next to write
bool PAUDiskWord(uint16_t d);                                                       // One read. false : no DMA for it

//
//      Sound (audio.c)
//
void AUDReset(void);
void AUDWrite(int channel,int reg,uint16_t d);                                      // reg 0 to 5 : LCH LCL LEN PER VOL DAT
void AUDChangedDMA(uint16_t was);
void AUDLine(void);
void AUDSetFilter(bool on);
void AUDFill(int16_t *stereo,int frames);                                           // The sound output's source
void AUDSetRate(int hertz);
int AUDGetSeparation(void);
void AUDSetSeparation(int percent);                                                 // 100 : as a real one. Less mixes the two
