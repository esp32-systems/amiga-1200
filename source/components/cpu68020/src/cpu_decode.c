// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_decode.c
//      Purpose :   68020 decoder : the table from opcode to handler.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

uint16_t *cpuDecode = NULL;

/**
 * @brief      Build the decoder from the patterns : every opcode each one matches (the
 *             fixed bits, with the free bits all their values) is given its handler.
 */
bool CPUInitialiseDecoder(void) {
    if (cpuDecode != NULL) return true;
    #ifdef RUNTIME
    cpuDecode = calloc(65536,sizeof(uint16_t));
    #else
    cpuDecode = heap_caps_calloc(65536,sizeof(uint16_t),MALLOC_CAP_INTERNAL);       // Read for every instruction
    if (cpuDecode == NULL) { LOG("The decoder is in slow memory");cpuDecode = calloc(65536,sizeof(uint16_t)); }
    #endif
    if (cpuDecode == NULL) return false;
    cpuFillDecoder(false);
    return true;
}

/**
 * @brief      For one processor or the other. What the 68000 hasn't got is illegal.
 */
void cpuFillDecoder(bool is68000) {
    memset(cpuDecode,0,65536 * sizeof(uint16_t));
    for (int i = 0;i < cpuPatternCount;i++) {
        const CPUPATTERN *p = &cpuPatterns[i];
        if (is68000 && !p->is68000) continue;
        uint32_t sub = p->free;
        while (true) {                                                              // Each value of the free bits
            cpuDecode[p->match | sub] = p->handler;
            if (sub == 0) break;
            sub = (sub - 1) & p->free;
        }
    }
}

/**
 * @brief      The name of an opcode's instruction, as the 68020 opcode map has it.
 *
 * @param[in]  opcode  The opcode
 *
 * @return     The name (e.g. "ADD.w"), or NULL if it is illegal.
 */
const char *CPUInstructionName(uint16_t opcode) {
    CPUInitialiseDecoder();
    uint16_t h = cpuDecode[opcode];
    return (h == 0) ? NULL : cpuNames[cpuHandlerNames[h]];
}
