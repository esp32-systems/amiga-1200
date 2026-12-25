// *******************************************************************************************
//
//      Name :      musashi.c
//      Purpose :   Musashi's 68EC020, a step at a time
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
#include <stdlib.h>
#include "m68kcpu.h"
#include "musashi.h"

uint8_t *musMemory;
bool musInterrupted;

unsigned int m68k_read_memory_8(unsigned int a) { return musMemory[(a & 0xFFFF) ^ 1]; }
unsigned int m68k_read_memory_16(unsigned int a) { return (m68k_read_memory_8(a) << 8) | m68k_read_memory_8(a + 1); }
unsigned int m68k_read_memory_32(unsigned int a) { return (m68k_read_memory_16(a) << 16) | m68k_read_memory_16(a + 2); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }
void m68k_write_memory_8(unsigned int a,unsigned int d) { musMemory[(a & 0xFFFF) ^ 1] = d; }
void m68k_write_memory_16(unsigned int a,unsigned int d) { m68k_write_memory_8(a,d >> 8);m68k_write_memory_8(a + 1,d); }
void m68k_write_memory_32(unsigned int a,unsigned int d) { m68k_write_memory_16(a,d >> 16);m68k_write_memory_16(a + 2,d); }

static int _Acknowledge(int level) { musInterrupted = true;return M68K_INT_ACK_AUTOVECTOR; }

void MUSInitialise(uint8_t *memory,bool is68000) {
    musMemory = memory;
    m68k_init();
    m68k_set_cpu_type(is68000 ? M68K_CPU_TYPE_68000 : M68K_CPU_TYPE_68EC020);
    m68k_set_int_ack_callback(_Acknowledge);
    m68k_pulse_reset();
    m68ki_cpu.reset_cycles = 0;
}

void MUSSetState(const MUSSTATE *s) {
    m68k_set_irq(0);
    m68ki_cpu.nmi_pending = 0;
    m68k_set_reg(M68K_REG_SR,s->sr);
    m68k_set_reg(M68K_REG_USP,s->usp);m68k_set_reg(M68K_REG_ISP,s->isp);m68k_set_reg(M68K_REG_MSP,s->msp);
    for (int i = 0;i < 16;i++) m68k_set_reg(M68K_REG_D0 + i,s->r[i]);
    m68k_set_reg(M68K_REG_PC,s->pc);
    m68k_set_reg(M68K_REG_VBR,s->vbr);m68k_set_reg(M68K_REG_CACR,s->cacr);m68k_set_reg(M68K_REG_CAAR,s->caar);
    m68k_set_reg(M68K_REG_SFC,s->sfc);m68k_set_reg(M68K_REG_DFC,s->dfc);
    m68ki_cpu.stopped = s->stopped ? STOP_LEVEL_STOP : 0;
}

void MUSGetState(MUSSTATE *s) {
    for (int i = 0;i < 16;i++) s->r[i] = m68k_get_reg(NULL,M68K_REG_D0 + i);
    s->usp = m68k_get_reg(NULL,M68K_REG_USP);s->isp = m68k_get_reg(NULL,M68K_REG_ISP);s->msp = m68k_get_reg(NULL,M68K_REG_MSP);
    s->sr = m68k_get_reg(NULL,M68K_REG_SR);s->pc = m68k_get_reg(NULL,M68K_REG_PC);
    s->vbr = m68k_get_reg(NULL,M68K_REG_VBR);s->cacr = m68k_get_reg(NULL,M68K_REG_CACR);s->caar = m68k_get_reg(NULL,M68K_REG_CAAR);
    s->sfc = m68k_get_reg(NULL,M68K_REG_SFC);s->dfc = m68k_get_reg(NULL,M68K_REG_DFC);
    s->stopped = m68ki_cpu.stopped != 0;
}

int MUSStep(int irqLevel) {
    musInterrupted = false;
    m68k_set_irq(irqLevel);
    SET_CYCLES(0);
    m68ki_check_interrupts();
    const int cycles = m68k_execute(1);
    REG_PC &= 0xFFFFFF;                                                             // (24 address lines : ours keeps no more)
    return cycles;
}
