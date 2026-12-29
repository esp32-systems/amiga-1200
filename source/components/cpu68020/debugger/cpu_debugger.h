// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   68000 debugger, on the board and in the runtime.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined (CPU_DEBUGGER = 1 in an application's
//      Makefile). cpu_core.c then calls its run loop CPUExecuteInstructions(), which
//      stops before an instruction at a break address (cpu.breakAddress[]), and defines
//      CPUExecute() to call DBGExecute(). Nothing is written into memory.
//
//      It is always on : Scroll Lock stops the program and shows the debugger. The runtime's -debug
//      option starts it stopped. See documents/library/cpu.md
//
//      The screen is drawn in the middle of the display's frame buffer, over what is there,
//      which is put back when it goes. While it shows, the application should not draw
//      (DBGIsShowing()).
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
void DBGSetMachine(void (*whenIdle)(void),void (*reset)(void));                     // While it waits, and to reset
int DBGExecute(int cycles);                                                         // CPUExecute(), under the debugger
void DBGNewFrame(void);                                                             // The machine : a frame begins (CY counts from it)
bool DBGIsShowing(void);                                                            // The debugger's screen is on the display.
void DBGKeyPressed(uint8_t code);                                                   // For every key, as it goes down, that isn't the menu's
int DBGDisassemble(uint32_t address,char *buffer);                                  // One instruction, returns its length.
int32_t DBGStepOverAddress(uint32_t address);                                       // After a call or TRAP there, else -1.

//
//      Defined in cpu_core.c.
//
int CPUExecuteInstructions(int cycles);                                             // The emulator's run loop.
