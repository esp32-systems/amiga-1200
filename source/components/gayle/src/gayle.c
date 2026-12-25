// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gayle.c
//      Purpose :   Gayle : its identity, and the IDE hard drive.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#include "gayle_module.h"

static int identityBit = 0;

void GAYReset(void) { identityBit = 0; }
uint32_t GAYRead(uint32_t a,int size) { return ((a & 0x8000) != 0) ? 0 : (size == 1) ? 0x7F : 0x7F7F; } // (Phase 9 : no drive yet)
void GAYWrite(uint32_t a,uint32_t d,int size) { }

/**
 * @brief      At $DE1000 : a bit at a time in bit 7, from the top. An A1200's is $D0. A write starts it again.
 */
uint8_t GAYReadIdentity(uint32_t a) {
    if ((a & 0xF000) != 0x1000) return 0;
    const uint8_t d = ((0xD0 << identityBit) & 0x80) | 0x7F;
    identityBit = (identityBit + 1) & 7;
    return d;
}
void GAYWriteIdentity(uint32_t a) { if ((a & 0xF000) == 0x1000) identityBit = 0; }
