// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      folder_module.h
//      Purpose :   A directory on the storage, as one of the Amiga's drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

#define FOL_DIRECTORY       "/software/amiga-1200/drive"
#define FOL_ROM_AT          (0x80)                                                  // In the board : its DiagArea

bool FOLIsWanted(void);
void FOLSetWanted(bool on);                                                         // From the next cold reset. Makes the directory
void FOLReset(bool isWanted);                                                       // Forget what was open. The board is there, or not
bool FOLIsThere(void);
uint8_t *FOLGetBoard(void);                                                         // Its 64K, to be read by the CPU
void FOLWrite(uint32_t a,uint32_t d);                                               // A long word written to it
