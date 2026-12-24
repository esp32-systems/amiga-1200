// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module_local.h
//      Purpose :   68020 emulation internals.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

typedef void (*CPUHANDLER)(uint32_t op,CPUSTATE *c,const uint16_t *pc,int32_t cyc);

//
//      Each gives the opcode bits that are fixed, those that may be anything, the handler, and the instruction's
//      name. Later ones replace earlier ones where they overlap. (Generated : src/cpu_patterns.c)
//
typedef struct _CPUPattern {
    uint16_t match,free,handler,name;
} CPUPATTERN;

extern const CPUPATTERN cpuPatterns[];
extern const int cpuPatternCount;
extern const char *const cpuNames[];
extern const uint16_t cpuHandlerNames[];                                            // Each handler's, in cpuNames[]
extern const char *const cpuFormats[];                                              // Its disassembly (scripts/generate.py)
extern const uint16_t cpuHandlerFormats[];
extern uint16_t *cpuDecode;                                                         // For each opcode, its handler (0 : illegal)

bool CPUInitialiseDecoder(void);
