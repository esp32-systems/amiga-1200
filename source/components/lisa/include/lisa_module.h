// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      lisa_module.h
//      Purpose :   Lisa : what is fetched, and the changes in each line, made into a picture.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Core 0 fills in a record for each line : what was fetched, and each register that was changed, with where. Core 1
//      draws from those, with its own copy of the registers. So nothing waits, and what is changed later in memory
//      doesn't matter.
//

#pragma once
#include "common_module.h"

bool LSAInitialise(void);
void LSAReset(void);
void LSAStartFrame(bool draw);
void LSAStartLine(int line,bool isLong);
void LSAEndLine(void);
void LSAWrite(int reg,uint16_t d,int beam);
void LSAForgetAfter(int beam);                                                      // The copper was stopped there

//
//      Room for some of the bitplanes' data : bytes for each plane, each plane's being spare after the last. block is -1
//      for a new one, and is set. NULL if there is no more room.
//
uint8_t *LSAAddFetch(int *block,int beam,int resolution,int fetchMode,int planes,int bytes,int *spare);
void LSASprite(int n,int beam,const uint16_t *a,const uint16_t *b);                 // A line of a sprite, 4 words each

uint16_t LSAReadCollisions(void);
uint16_t LSAReadColour(int n);

bool LSAReady(void);                                                                // It has caught up
void LSAWait(void);                                                                 // Until it has
void LSARedraw(void);                                                               // Everything, as something else was drawn
void LSASetView(int left,int width);                                                // In low resolution pixels. 352 is usual
