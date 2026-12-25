// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gayle_module.h
//      Purpose :   Gayle : its identity, and the IDE hard drive.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

void GAYReset(void);
uint32_t GAYRead(uint32_t a,int size);                                              // $DAxxxx
void GAYWrite(uint32_t a,uint32_t d,int size);
uint8_t GAYReadIdentity(uint32_t a);                                                // $DExxxx
void GAYWriteIdentity(uint32_t a);
