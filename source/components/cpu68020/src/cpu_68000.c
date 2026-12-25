// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_68000.c
//      Purpose :   The same handlers again, as an A500's 68000 does them.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      CPU_68000 changes what cpu_execute.h's macros do : the times, indexed addresses, MOVEM and MOVE from SR. The rest that
//      differs is decided in cpu_core.c, by cpu.is68000. Those the 68000 hasn't got are here, but never reached.
//

#define CPU_68000

#include "cpu_module.h"
#include "cpu_module_local.h"
#include "cpu_execute.h"

void cpuReturn(void);
void cpuResetDevices(void);
void cpuDivideLong(uint32_t extension,uint32_t divisor);
bool cpuGetControl(int n,uint32_t *value);
bool cpuSetControl(int n,uint32_t value);

#define RARE                __attribute__((noinline))
#ifdef RUNTIME
#define HOT(name)           __attribute__((noinline))
#else
#define HOT(name)           __attribute__((noinline,section(".text.cpu000." #name)))
#endif
#define HOTTEST(name)       HOT(name)

static RARE void _ILLEGAL(uint32_t op,CPUSTATE *c,const uint16_t *pc,int32_t cyc) {
    EXCEPTION((op >> 12) == 0xA ? 10 : (op >> 12) == 0xF ? 11 : 4,0,PCOF(pc - 1),0);
    c->isTraced = false;
    LEAVE();
}

#define cpuHandlers cpuHandlers000
#define CPU_TABLE
#include "cpu_handlers.h"
