// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      work.h
//      Purpose :   What the chips have to do, to time it.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

void WRKInitialise(void);
void WRKBlit(uint8_t *chip,int kind,int rows,int words);
void WRKCopyLine(const uint8_t *chip,uint8_t *to,int planes,int bytes);
void WRKDrawLine(const uint8_t *from,uint8_t *row,int planes,int bytes,int scale,bool ham);
void WRKSound(const uint8_t *chip,int16_t *out,int count);
