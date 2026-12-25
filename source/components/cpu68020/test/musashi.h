// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      musashi.h
//      Purpose :   Musashi, kept apart from ours as their names clash.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t r[16];                                                                 // D0-D7 A0-A7
    uint32_t usp,isp,msp,sr,pc,vbr,cacr,caar,sfc,dfc;
    bool stopped;
} MUSSTATE;

extern uint8_t *musMemory;                                                          // 64K, words in the host's order
extern bool musInterrupted;                                                         // It took one after the instruction

void MUSInitialise(uint8_t *memory,bool is68000);
void MUSSetState(const MUSSTATE *s);
void MUSGetState(MUSSTATE *s);
int MUSStep(int irqLevel);                                                         // Gives its cycles
