// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module.h
//      Purpose :   Motorola 68EC020 CPU emulation, interface.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Memory is kept as 16 bit words in the host's order, so a word is one read, and a byte is at its address with
//      the bottom bit changed. Chip RAM, from 0, is reached directly. Everything else is by 64K pages, or if a page
//      has none, by calling the machine.
//

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <common_module.h>

#define CPU_PAGES           (256)                                                   // Of 64K : 24 bits of address
#define CPU_ADDRESS         (0xFFFFFF)

typedef struct _CPUState {
    uint32_t r[16];                                                                 // D0-D7, then A0-A7
    int32_t fn;                                                                     // N is its top bit
    uint32_t fz;                                                                    // Z is set if this is 0
    int32_t fv;                                                                     // V is its top bit
    uint32_t fc,fx;                                                                 // C and X, 0 or 1
    uint32_t limit;                                                                 // Below this is chip RAM, read directly
    uint8_t *chip;
    int32_t chipWait;                                                               // Extra cycles, each time it is used
    int32_t chipWriteWait;                                                          // The same for a write : it doesn't wait for the end
    int32_t fetchCost;                                                              // Extra for each word of code
    const uint16_t *decode;                                                         // Each opcode's handler, by number
    const void *handlers;                                                           // And where that is
    int32_t cyc;                                                                    // Cycles left (when it isn't in a register)
    const uint16_t *pc;                                                             // Where it is, in the host's memory
    uintptr_t pcBase;                                                               // Which is this + the 68020's address
    uint32_t codeStart,codeSize;                                                    // What pcBase is right for
    const uint16_t *loopFrom,*loopTo;                                               // The short loop it is in (the cache)
    int32_t fetchFull,fetchLoop;                                                    // fetchCost, outside one and in one
    int32_t fetchChip,fetchOther;                                                   // fetchFull, for code in chip RAM and not
    int32_t given;                                                                  // What CPUExecute() was asked for
    int32_t saved;                                                                  // Cycles put by, by CPUAttention()
    uint32_t s,m,t1,t0;                                                             // Supervisor, master, trace : 0 or 1
    uint32_t intMask,irqLevel;
    uint32_t usp,isp,msp;                                                           // The one in use is in r[15]
    uint32_t vbr,sfc,dfc,cacr,caar;
    bool nmiTaken,stopped,halted;
    bool isTraced;                                                                  // The instruction to run is to be traced
    int32_t breakAddress[2];                                                        // -1 if not used
    bool breakHit;
    uint64_t totalCycles;
    bool is68000;                                                                   // It is one, and not a 68020
    bool isFault,isWriteFault;                                                      // 68000 : it used an odd address
    bool isRunning,irqWaits;                                                        // 68000 : an instruction raised the interrupt
    const uint16_t *started;                                                        // 68000 : after the opcode of the one it is doing
    uint32_t faultRegisters[16],faultSR;                                            // The registers when it did
    uint32_t fault;                                                                 // which was this
    int32_t counted;                                                                // What an instruction counts for reaching the bus
    uint8_t *readPage[CPU_PAGES];                                                   // The host's address of each page, or NULL
    uint8_t *writePage[CPU_PAGES];
} CPUSTATE;

extern CPUSTATE cpu;

typedef struct _CPUMachine {                                                        // What the machine does. Sizes are 1, 2, 4
    uint32_t (*read)(uint32_t address,int size);
    void (*write)(uint32_t address,uint32_t data,int size);
    void (*reset)(void);                                                            // RESET
    void (*code)(uint32_t address);                                                 // It ran where there is no memory. Can be NULL
} CPUMACHINE;

#define CPU_SR_T1           (0x8000)
#define CPU_SR_T0           (0x4000)
#define CPU_SR_S            (0x2000)
#define CPU_SR_M            (0x1000)

bool CPUInitialise(const CPUMACHINE *machine,uint8_t *chip,uint32_t chipSize);      // false : not enough memory
void CPUSetPages(int first,int count,uint8_t *read,uint8_t *write);                 // Either can be NULL
void CPUSetModel(bool is68000,uint32_t chipSize);                                   // Then CPUReset()
void CPUShowChip(bool on);                                                          // Chip RAM from 0, or the pages there
void CPUReset(void);
int CPUExecute(int cycles);                                                         // At least. Gives how many
int CPUCyclesLeft(void);                                                            // While it runs, from the machine's calls
void CPUAttention(void);                                                            // Look at the interrupts again
void CPUTakeCycles(int cycles);                                                     // The machine needed these
void CPUSetCosts(int chip,int chipWrite,int fetchChip,int fetchOther);              // See cpu_core.c
void CPUEndSoon(void);                                                              // End CPUExecute() after this instruction, the rest unused
void CPUHoldIRQ(void);                                                              // From a write : one more instruction before it
void CPUSetIRQ(int level);

uint32_t CPUGetSR(void);
void CPUSetSR(uint32_t sr);
uint32_t CPUGetPC(void);
void CPUSetPC(uint32_t address);
uint32_t CPURead(uint32_t address,int size);                                        // As the CPU would
void CPUWrite(uint32_t address,uint32_t data,int size);
uint16_t CPUPeek16(uint32_t address);                                               // Only memory, never chips
const char *CPUInstructionName(uint16_t opcode);                                    // e.g. "ADD.w", or NULL if illegal
int CPUDisassemble(uint32_t address,uint16_t (*read16)(uint32_t),char *buffer);     // Gives the length in bytes
