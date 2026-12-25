// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      akiko_module.h
//      Purpose :   What a CD32 has more than an A1200 : Akiko, its CD drive, and memory that is kept.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

void AKIReset(void);
uint32_t AKIRead(uint32_t a,int size);                                              // At $B80000
void AKIWrite(uint32_t a,uint32_t d,int size);
void AKIEvent(void);
void AKIUpdate(void);                                                               // Each frame
bool AKIIsInterrupting(void);                                                       // On INT2
void AKISetMute(bool on);                                                           // The CD's music, by the CIA
void AKIMix(int16_t *stereo,int frames,int rate);                                   // Add the CD's music to these

bool CDInsert(const char *name);                                                    // CUE or ISO on the storage. NULL takes it out. false : it isn't one
const char *CDWhere(void);                                                          // "" if there isn't one
