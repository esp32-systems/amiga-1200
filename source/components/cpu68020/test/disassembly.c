// *******************************************************************************************
//
//      Name :      disassembly.c
//      Purpose :   Every opcode's disassembly, against Musashi's : its length, and its name.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
#include <ctype.h>
#include "cpu_module.h"
#include "cpu_module_local.h"

int m68k_disassemble(char *text,unsigned int pc,unsigned int type);
extern uint8_t *musMemory;
static uint8_t memory[0x10000];
void COMPrint(char *format,...) { }
static uint16_t _Read(uint32_t a) { return *(uint16_t *)(memory + (a & 0xFFFE)); }
static uint32_t _R(uint32_t a,int size) { return 0; }
static void _W(uint32_t a,uint32_t d,int size) { }
static const CPUMACHINE machine = { _R,_W,NULL,NULL };

int main(int argc,char *argv[]) {
    if (!CPUInitialise(&machine,memory,0x10000)) return 2;
    musMemory = memory;
    int bad = 0,tried = 0,shown = 0;
    for (int op = 0;op < 0x10000;op++) for (int n = 0;n < 60;n++) {
        if (cpuDecode[op] == 0 || (op & 0xFFC0) == 0x06C0) continue;
        uint32_t seed = op * 31 + n * 7919 + 12345;
        for (int i = 0;i < 12;i++) { seed = seed * 1103515245 + 12345;*(uint16_t *)(memory + 0x1000 + i * 2) = seed >> 12; }
        for (int i = 1;i < 12;i++) {                                                // Any could be a long index : a real one
            uint16_t *w = (uint16_t *)(memory + 0x1000 + i * 2);
            if (*w & 0x100) { *w &= ~8;if ((*w & 0x30) == 0) *w |= 0x10;if ((*w & 7) == 4) *w ^= 1;if (*w & 0x40) *w &= ~4; }
        }
        *(uint16_t *)(memory + 0x1000) = op;
        const uint16_t ext = _Read(0x1002);

        char ours[200],theirs[200];
        const int a = CPUDisassemble(0x1000,_Read,ours),b = m68k_disassemble(theirs,0x1000,4) & 0xFF;
        if (strncmp(theirs,"dc.w",4) == 0) continue;                                // (It looks at bits that a 68020 ignores.)
        char x[16] = "",y[16] = "";
        for (int i = 0;i < 15 && isalnum((uint8_t)ours[i]);i++) { x[i] = ours[i];x[i + 1] = 0; }
        for (int i = 0;i < 15 && isalnum((uint8_t)theirs[i]);i++) { y[i] = theirs[i];y[i + 1] = 0; }
        tried++;
        if (a == b && strcmp(x,y) == 0) continue;
        bad++;
        if (shown++ < 30) printf("%04X %04X %04X : %s (%d), Musashi's %s (%d)\n",op,ext,_Read(0x1004),ours,a,theirs,b);
    }
    printf("%d disassembled, %d failures\n",tried,bad);
    return bad != 0;
}
