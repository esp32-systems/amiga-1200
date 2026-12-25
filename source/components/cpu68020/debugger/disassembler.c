// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disassembler.c
//      Purpose :   68000 debugger : disassembly, and where step over stops.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "common_module.h"
#include "cpu_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param      buffer   The text
 *
 * @return     The instruction's length
 */
int DBGDisassemble(uint32_t address,char *buffer) {
    return CPUDisassemble(address,CPUPeek16,buffer);
}

/**
 * @brief      Where step over stops : after a subroutine call (BSR, JSR) or a TRAP.
 *
 * @param[in]  address  The instruction
 *
 * @return     The address after it, or -1 if it is not one of those.
 */
int32_t DBGStepOverAddress(uint32_t address) {
    uint16_t op = CPUPeek16(address);
    bool call = (op & 0xFF00) == 0x6100 ||                                          // BSR
                (op & 0xFFC0) == 0x4E80 ||                                          // JSR
                (op & 0xFFF0) == 0x4E40;                                            // TRAP
    if (!call) return -1;
    char text[96];
    return (address + DBGDisassemble(address,text)) & 0xFFFFFF;
}
