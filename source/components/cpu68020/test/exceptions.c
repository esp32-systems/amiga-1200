// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      exceptions.c
//      Purpose :   What the random tests can't : frames, tracing, stacks, control registers, odd addresses.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The answers are from Motorola's MC68020 User's Manual : tracing in 6.1.7, interrupts in 6.1.9, frames in 6.4.
//

#include <stdarg.h>
#include "cpu_module.h"
#include "cpu_module_local.h"

static uint8_t memory[0x10000];
static int failures = 0,checks = 0;
void COMPrint(char *format,...) { }
static uint32_t _R(uint32_t a,int size) { return 0; }
static void _W(uint32_t a,uint32_t d,int size) { }
static const CPUMACHINE machine = { _R,_W,NULL,NULL };

static void _Poke(uint32_t a,int count,...) {
    va_list args;
    va_start(args,count);
    for (int i = 0;i < count;i++) *(uint16_t *)(memory + a + i * 2) = va_arg(args,int);
    va_end(args);
}
static uint32_t _Word(uint32_t a) { return CPUPeek16(a); }
static uint32_t _Long(uint32_t a) { return (CPUPeek16(a) << 16) | CPUPeek16(a + 2); }
static void _Is(const char *what,uint32_t is,uint32_t want) {
    checks++;
    if (is != want) { failures++;printf("%s : %X, and not %X\n",what,is,want); }
}

//      Vector n goes to $2000 + n * 16. Code is at $1000, ISP $8000, MSP $9000, USP $A000.
static void _Start(uint32_t sr) {
    memset(memory,0,sizeof(memory));
    for (int i = 0;i < 0x8000;i += 2) _Poke(i,1,0x4E71);
    for (int v = 0;v < 256;v++) _Poke(v * 4,2,0,0x2000 + v * 16);
    CPUSetSR(0x2700);
    cpu.stopped = cpu.halted = cpu.nmiTaken = false;cpu.irqLevel = 0;cpu.vbr = 0;cpu.cacr = 0;
    cpu.isp = 0x8000;cpu.msp = 0x9000;cpu.usp = 0xA000;cpu.r[15] = 0x8000;
    CPUSetSR(sr);CPUSetPC(0x1000);
}
static void _Frame(const char *what,int vector,int format,uint32_t sr,uint32_t pc,uint32_t address,uint32_t from) {
    char text[80];
    #define T(x) (snprintf(text,80,"%s, %s",what,x),text)
    _Is(T("the PC"),CPUGetPC(),0x2000 + vector * 16);
    _Is(T("the stack"),cpu.r[15],from - ((format == 2) ? 12 : 8));
    _Is(T("the SR pushed"),_Word(cpu.r[15]),sr);
    _Is(T("the PC pushed"),_Long(cpu.r[15] + 2),pc);
    _Is(T("the format"),_Word(cpu.r[15] + 6),(format << 12) | (vector * 4));
    if (format == 2) _Is(T("the address"),_Long(cpu.r[15] + 8),address);
    _Is(T("supervisor, no trace"),CPUGetSR() & 0xE000,0x2000);
}

int main(int argc,char *argv[]) {
    if (!CPUInitialise(&machine,memory,0x10000)) return 2;
    //
    //      Exceptions from instructions. Those that go to the next instruction have it in the frame ; the rest, their own.
    //
    _Start(0x0000);_Poke(0x1000,1,0x4AFC);CPUExecute(1);_Frame("ILLEGAL",4,0,0x0000,0x1000,0,0x8000);
    _Start(0x0000);_Poke(0x1000,1,0xA123);CPUExecute(1);_Frame("Line A",10,0,0x0000,0x1000,0,0x8000);
    _Start(0x0000);_Poke(0x1000,2,0xF200,0x0000);CPUExecute(1);_Frame("Line F, no FPU",11,0,0x0000,0x1000,0,0x8000);
    _Start(0x0000);_Poke(0x1000,2,0x46FC,0x2700);CPUExecute(1);_Frame("MOVE to SR, user",8,0,0x0000,0x1000,0,0x8000);
    _Start(0x0000);_Poke(0x1000,1,0x40C0);CPUExecute(1);_Frame("MOVE from SR, user",8,0,0x0000,0x1000,0,0x8000);
    _Start(0x0000);_Poke(0x1000,2,0x4E7A,0x0801);CPUExecute(1);_Frame("MOVEC, user",8,0,0x0000,0x1000,0,0x8000);
    _Start(0x2000);_Poke(0x1000,2,0x4E7A,0x0806);CPUExecute(1);_Frame("MOVEC, a 68040's",4,0,0x2000,0x1000,0,0x8000);
    _Start(0x0000);_Poke(0x1000,1,0x4E45);CPUExecute(1);_Frame("TRAP #5",37,0,0x0000,0x1002,0,0x8000);
    _Start(0x0002);_Poke(0x1000,1,0x4E76);CPUExecute(1);_Frame("TRAPV",7,2,0x0002,0x1002,0x1000,0x8000);
    _Start(0x0000);_Poke(0x1000,2,0x50FA,0x1234);CPUExecute(1);_Frame("TRAPT.W",7,2,0x0000,0x1004,0x1000,0x8000);
    _Start(0x0000);cpu.r[1] = 0;_Poke(0x1000,1,0x80C1);CPUExecute(1);_Is("DIVU by 0, the PC",CPUGetPC(),0x2050);
    _Is("DIVU by 0, its address",_Long(cpu.r[15] + 8),0x1000);_Is("DIVU by 0, the PC pushed",_Long(cpu.r[15] + 2),0x1002);
    _Start(0x0000);cpu.r[0] = 5;cpu.r[1] = 4;_Poke(0x1000,1,0x4181);CPUExecute(1);_Is("CHK, the PC",CPUGetPC(),0x2060);
    _Is("CHK, the format",_Word(cpu.r[15] + 6),0x2018);_Is("CHK, its address",_Long(cpu.r[15] + 8),0x1000);
    //
    //      Tracing : T1 after every instruction, T0 only when it goes somewhere (or writes the SR).
    //
    _Start(0xA000);CPUExecute(1);CPUExecute(1);
    _Is("T1, then the handler",CPUGetPC() - 2,0x2090);_Is("T1, the format",_Word(0x8000 - 6),0x2024);
    _Is("T1, the PC pushed",_Long(0x8000 - 10),0x1002);_Is("T1, its address",_Long(0x8000 - 4),0x1000);
    _Start(0x6000);CPUExecute(1);CPUExecute(1);_Is("T0, two NOPs",CPUGetPC(),0x1004);
    _Start(0x6000);_Poke(0x1000,1,0x6002);CPUExecute(1);CPUExecute(1);_Is("T0, BRA : the handler",CPUGetPC() - 2,0x2090);
    _Is("T0, BRA : the PC pushed",_Long(0x8000 - 10),0x1004);
    _Start(0x6000);_Poke(0x1000,2,0x007C,0x0001);CPUExecute(1);_Is("T0, ORI to SR",CPUGetPC(),0x2090);
    _Start(0x6000);cpu.r[0] = 1;_Poke(0x1000,2,0x51C8,0xFFFE);CPUExecute(1);_Is("T0, DBRA to itself",CPUGetPC(),0x2090);
    _Start(0x6000);_Poke(0x1000,1,0x6702);cpu.fz = 1;CPUExecute(1);CPUExecute(1);_Is("T0, BEQ not taken",CPUGetPC(),0x1004);
    _Start(0x2000);_Poke(0x1000,1,0x46FC);_Poke(0x1002,1,0xA000);CPUExecute(1);CPUExecute(1);_Is("T1 set : the one after",CPUGetPC(),0x2090);_Is("T1 set : its address",_Long(0x8000 - 4),0x1004);
    //
    //      Interrupts, with one stack and with two.
    //
    _Start(0x0000);CPUSetIRQ(3);CPUExecute(1);cpu.irqLevel = 0;_Is("IRQ 3 : the handler",CPUGetPC() - 2,0x2000 + 27 * 16);
    _Is("IRQ 3 : the format",_Word(0x8000 - 2),27 * 4);_Is("IRQ 3 : the PC",_Long(0x8000 - 6),0x1000);_Is("IRQ 3 : the mask",(CPUGetSR() >> 8) & 7,3);
    _Start(0x2300);CPUSetIRQ(3);CPUExecute(1);_Is("IRQ 3, masked",CPUGetPC(),0x1002);
    _Start(0x3000);CPUSetIRQ(3);CPUExecute(1);cpu.irqLevel = 0;_Is("IRQ, master : on the ISP",cpu.r[15],0x8000 - 8);
    _Is("IRQ, master : M is off",CPUGetSR() & 0x3000,0x2000);_Is("IRQ, master : thrown away",_Word(0x8000 - 2),0x1000 | (27 * 4));
    _Is("IRQ, master : the MSP's",_Word(0x9000 - 2),27 * 4);
    _Is("IRQ, master : its SR",_Word(0x9000 - 8),0x3000);_Is("IRQ, master : the other SR has S and M",_Word(0x8000 - 8),0x3000);
    _Poke(CPUGetPC(),1,0x4E73);CPUExecute(1);
    _Is("RTE from both : the PC",CPUGetPC(),0x1000);_Is("RTE from both : the SR",CPUGetSR(),0x3000);
    _Is("RTE from both : the MSP",cpu.r[15],0x9000);_Is("RTE from both : the ISP",cpu.isp,0x8000);
    _Start(0x2000);_Poke(0x1000,2,0x4E72,0x2000);CPUExecute(50);_Is("STOP",cpu.stopped,1);
    CPUSetIRQ(1);CPUExecute(1);cpu.irqLevel = 0;_Is("STOP, then an interrupt",_Long(0x8000 - 6),0x1004);
    _Start(0x2700);CPUSetIRQ(7);CPUExecute(1);_Is("IRQ 7 isn't masked",CPUGetPC() - 2,0x2000 + 31 * 16);CPUExecute(1);_Is("IRQ 7 : once",CPUGetPC(),0x2000 + 31 * 16 + 4);
    //
    //      Registers.
    //
    _Start(0x2000);cpu.r[0] = 0x4000;_Poke(0x1000,2,0x4E7B,0x0801);CPUExecute(1);_Poke(0x4000 + 40,2,0,0x3456);
    _Poke(0x1004,1,0xA000);CPUExecute(1);_Is("The VBR moves the vectors",CPUGetPC(),0x3456);
    _Start(0x2000);cpu.r[0] = 0xFFFFFFFF;_Poke(0x1000,4,0x4E7B,0x0002,0x4E7A,0x1002);CPUExecute(1);CPUExecute(1);
    _Is("CACR keeps E and F",cpu.r[1],3);
    _Start(0x2000);cpu.r[0] = 0x7000;_Poke(0x1000,2,0x4E7B,0x0803);CPUExecute(1);_Is("MOVEC to MSP",cpu.msp,0x7000);_Is("MOVEC to MSP : not A7",cpu.r[15],0x8000);
    _Start(0x3000);cpu.r[0] = 0x7000;_Poke(0x1000,2,0x4E7B,0x0803);CPUExecute(1);_Is("MOVEC to MSP, in use",cpu.r[15],0x7000);
    //
    //      Odd addresses : fine for data, not for code.
    //
    _Start(0x0000);cpu.r[8] = 0x5001;cpu.r[0] = 0x12345678;_Poke(0x1000,2,0x2080,0x2210);CPUExecute(1);CPUExecute(1);
    _Is("MOVE.L at an odd address",cpu.r[1],0x12345678);_Is("the same, in memory",_Long(0x5002),0x34567800 | (_Long(0x5002) & 0xFF));
    _Start(0x0000);cpu.r[8] = 0x5001;_Poke(0x1000,1,0x4ED0);CPUExecute(1);_Is("JMP to an odd address",CPUGetPC(),0x2030);
    _Is("JMP to an odd address : the format",_Word(cpu.r[15] + 6),0xA00C);
    //
    //      A 68000 : a traced jump to an odd address. (Supercars)
    //
    CPUSetModel(true,0x10000);
    _Start(0xA000);_Poke(0x1000,2,0x6000,0x0031);CPUExecute(1);_Is("68000, BRA to an odd address, not traced",CPUGetPC(),0x2030);
    _Is("the same, its status",_Word(cpu.r[15]),0x6016);_Is("the same, its address",_Long(cpu.r[15] + 2),0x1033);_Is("the same, its PC",_Long(cpu.r[15] + 10),0x1002);
    _Start(0x2000);cpu.r[8] = 0x55001100;_Poke(0x1000,1,0x4ED0);_Poke(0x1100,2,0x43FA,0xFFFE);CPUExecute(1);CPUExecute(1);
    _Is("The PC keeps its top byte",cpu.r[9],0x55001100);
    printf("%d checks, %d failures\n",checks,failures);
    return failures != 0;
}
