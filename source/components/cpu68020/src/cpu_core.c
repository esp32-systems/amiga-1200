// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_core.c
//      Purpose :   Motorola 68EC020 : running it, exceptions, and what the handlers call.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"
#include "cpu_execute.h"

CPUSTATE cpu;
static const CPUMACHINE *machine;
static uint16_t *nowhere;                                                           // 64K of illegal instructions
static uint32_t chipSize;

void cpuReturn(void);
void cpuResetDevices(void);
void cpuDivideLong(uint32_t extension,uint32_t divisor);
bool cpuGetControl(int n,uint32_t *value);
bool cpuSetControl(int n,uint32_t value);

#ifdef RUNTIME
#define RARE                __attribute__((noinline))
#define HOT(name)           __attribute__((noinline))
#define HOTTEST(name)       HOT(name)
#define QUICK
#else
#include "esp_attr.h"
#define RARE                __attribute__((noinline))
#define HOT(name)           __attribute__((noinline,section(".text.cpu." #name)))
#define HOTTEST(name)       __attribute__((noinline,section(".iram1.cpu." #name)))  // In internal RAM
#define QUICK               IRAM_ATTR
#endif

// *******************************************************************************************
//
//                                          Handlers
//
// *******************************************************************************************

static const CPUHANDLER cpuHandlers[];

//
//      Lines A and F have their own vectors. It isn't traced, as it doesn't run.
//
static RARE void _ILLEGAL(uint32_t op,CPUSTATE *c,const uint16_t *pc,int32_t cyc) {
    if (c->pcBase == (uintptr_t)nowhere - c->codeStart && machine->code != NULL) machine->code(PCOF(pc - 1) & CPU_ADDRESS);
    EXCEPTION((op >> 12) == 0xA ? 10 : (op >> 12) == 0xF ? 11 : 4,0,PCOF(pc - 1),0);
    c->isTraced = false;
    LEAVE();
}

#include "cpu_handlers.h"

// *******************************************************************************************
//
//      Memory that isn't chip RAM, or is at an odd address
//
// *******************************************************************************************

//
//      A 68000 can't reach a word at an odd address. The instruction is let finish, without it, and then there is an address error.
//
static uint32_t _Fault(uint32_t a,bool isWrite) {
    if (!cpu.isFault) {
        cpu.isFault = true;cpu.fault = a;cpu.isWriteFault = isWrite;
        memcpy(cpu.faultRegisters,cpu.r,sizeof(cpu.faultRegisters));cpu.faultSR = CPUGetSR();
    }
    CPUAttention();
    return 0;
}

uint32_t QUICK cpuRead8(uint32_t a) {
    a &= CPU_ADDRESS;
    if (a < cpu.limit) { cpu.cyc -= cpu.chipWait;return cpu.chip[a ^ 1]; }
    const uint8_t *p = cpu.readPage[a >> 16];
    return (p != NULL) ? p[(a & 0xFFFF) ^ 1] : machine->read(a,1);
}
uint32_t QUICK cpuRead16(uint32_t all) {
    const uint32_t a = all & CPU_ADDRESS;
    if (a & 1) { if (cpu.is68000) return _Fault(all,false);const uint32_t h = cpuRead8(a) << 8;return h | cpuRead8(a + 1); }
    if (a < cpu.limit) { cpu.cyc -= cpu.chipWait;return *(WORD16 *)(cpu.chip + a); }
    const uint8_t *p = cpu.readPage[a >> 16];
    return (p != NULL) ? *(WORD16 *)(p + (a & 0xFFFF)) : machine->read(a,2);
}
uint32_t QUICK cpuRead32(uint32_t all) {
    const uint32_t a = all & CPU_ADDRESS;
    if (a & 1) { if (cpu.is68000) return _Fault(all,false);uint32_t v = cpuRead8(a);v = (v << 16) | cpuRead16(a + 1);return (v << 8) | cpuRead8(a + 3); }
    if (a >= cpu.limit && (a & 0xFFFF) != 0xFFFE) {
        const uint8_t *p = cpu.readPage[a >> 16];
        if (p == NULL) return machine->read(a,4);
        p += a & 0xFFFF;
        return ((uint32_t)*(WORD16 *)p << 16) | *(WORD16 *)(p + 2);
    }
    const uint32_t h = cpuRead16(a) << 16;
    return h | cpuRead16(a + 2);
}

void QUICK cpuWrite8(uint32_t a,uint32_t d) {
    a &= CPU_ADDRESS;
    if (a < cpu.limit) { cpu.cyc -= cpu.chipWriteWait;cpu.chip[a ^ 1] = d;return; }
    uint8_t *p = cpu.writePage[a >> 16];
    if (p != NULL) p[(a & 0xFFFF) ^ 1] = d; else machine->write(a,d & 0xFF,1);
}
void QUICK cpuWrite16(uint32_t all,uint32_t d) {
    const uint32_t a = all & CPU_ADDRESS;
    if (a & 1) { if (cpu.is68000) { _Fault(all,true);return; } cpuWrite8(a,d >> 8);cpuWrite8(a + 1,d);return; }
    if (a < cpu.limit) { cpu.cyc -= cpu.chipWriteWait;*(WORD16 *)(cpu.chip + a) = d;return; }
    uint8_t *p = cpu.writePage[a >> 16];
    if (p != NULL) *(WORD16 *)(p + (a & 0xFFFF)) = d; else machine->write(a,d & 0xFFFF,2);
}
void QUICK cpuWrite32(uint32_t all,uint32_t d) {
    const uint32_t a = all & CPU_ADDRESS;
    if (a & 1) { if (cpu.is68000) { _Fault(all,true);return; } cpuWrite8(a,d >> 24);cpuWrite16(a + 1,d >> 8);cpuWrite8(a + 3,d);return; }
    if (a >= cpu.limit && (a & 0xFFFF) != 0xFFFE) {
        uint8_t *p = cpu.writePage[a >> 16];
        if (p == NULL) { machine->write(a,d,4);return; }
        p += a & 0xFFFF;
        *(WORD16 *)p = d >> 16;*(WORD16 *)(p + 2) = d;
        return;
    }
    cpuWrite16(a,d >> 16);cpuWrite16(a + 2,d);
}

uint32_t CPURead(uint32_t a,int size) { return (size == 1) ? cpuRead8(a) : (size == 2) ? cpuRead16(a) : cpuRead32(a); }
void CPUWrite(uint32_t a,uint32_t d,int size) { if (size == 1) cpuWrite8(a,d); else if (size == 2) cpuWrite16(a,d); else cpuWrite32(a,d); }

uint16_t CPUPeek16(uint32_t a) {
    a &= CPU_ADDRESS & ~1;
    if (a < cpu.limit) return *(WORD16 *)(cpu.chip + a);
    const uint8_t *p = cpu.readPage[a >> 16];
    return (p != NULL) ? *(WORD16 *)(p + (a & 0xFFFF)) : 0;
}

// *******************************************************************************************
//
//                                      Where code is
//
// *******************************************************************************************

//
//      What a word of code costs where it is : chip RAM is shared with the display, other memory isn't. With the cache off,
//      a loop is as slow as anything else.
//
static void _FetchCosts(void) {
    const uint32_t start = cpu.codeStart & CPU_ADDRESS;
    cpu.fetchFull = (start < cpu.limit || (cpu.is68000 && start == 0xC00000)) ? cpu.fetchChip : cpu.fetchOther; // (An A500's other RAM is on the chips' bus too.)
    cpu.fetchLoop = (cpu.cacr & 1) ? 0 : cpu.fetchFull;
}

/**
 * @brief      Extra cycles : each read of chip RAM, each write, and for each word of code there, and elsewhere.
 */
void CPUSetCosts(int chip,int chipWrite,int fetchChip,int fetchOther) {
    const bool inLoop = cpu.fetchCost == cpu.fetchLoop && cpu.fetchLoop != cpu.fetchFull;
    cpu.chipWait = chip;cpu.chipWriteWait = chipWrite;cpu.fetchChip = fetchChip;cpu.fetchOther = fetchOther;
    _FetchCosts();
    cpu.fetchCost = inLoop ? cpu.fetchLoop : cpu.fetchFull;
}

/**
 * @brief      Set the PC to anywhere (even). Pages that follow on in the host's memory are taken together.
 *
 *             Only 24 bits of it reach the bus, but it keeps all 32 : a program can see the rest, with PC relative addresses and
 *             in what is pushed.
 */
void CPUSetPC(uint32_t address) {
    CPUSTATE *c = &cpu;
    const uint32_t high = address & ~CPU_ADDRESS;
    address &= CPU_ADDRESS & ~1;
    if (address < c->limit) {
        c->pcBase = (uintptr_t)c->chip;c->codeStart = 0;c->codeSize = c->limit;
    } else {
        int from = address >> 16,to = from;
        uint8_t *p = c->readPage[from];
        if (p == NULL) {
            c->pcBase = (uintptr_t)nowhere - (from << 16);
        } else {
            while (from > (int)(c->limit >> 16) && c->readPage[from - 1] == c->readPage[from] - 0x10000) from--;
            while (to < CPU_PAGES - 1 && c->readPage[to + 1] == c->readPage[to] + 0x10000) to++;
            c->pcBase = (uintptr_t)c->readPage[from] - (from << 16);
        }
        c->codeStart = from << 16;c->codeSize = (to - from + 1) << 16;
    }
    c->pc = (const uint16_t *)(c->pcBase + address);
    c->pcBase -= high;c->codeStart += high;
    c->loopFrom = c->loopTo = NULL;
    _FetchCosts();c->fetchCost = c->fetchFull;
}
uint32_t CPUGetPC(void) { return (uint32_t)((uintptr_t)cpu.pc - cpu.pcBase); }

static void _Push16(uint32_t d) { cpu.r[15] -= 2;cpuWrite16(cpu.r[15],d); }
static void _Push32(uint32_t d) { cpu.r[15] -= 4;cpuWrite32(cpu.r[15],d); }

//
//      A 68000's address error, from an instruction or a jump. The PC pushed is of the last word it had used by then. That is
//      before the end only for a MOVE, which may not have read all of where it is going. (From SingleStepTests' frames. Double
//      Dragon 2 makes one on purpose, and looks for the instruction with it.)
//
//      A jump's is of the word after its opcode, and BSR's is where it was going. Its status has bit 3 clear, as the others have.
//      (From FS-UAE's frames. SingleStepTests' have 4 less than where it was going, and the bit set, but Supercars finds the end
//      of its BRA from this PC, and goes on from there.) The instruction didn't finish, so it isn't traced. Supercars' code is
//      decoded by its trace exception, and would be decoded once too often.
//
static void _AddressError(uint32_t address,bool isJump,uint32_t sr) {
    CPUSTATE *c = &cpu;
    if (isJump && (c->started[-1] & 0xFFC0) == 0x4E80) c->r[15] += 4;               // (JSR looks before it pushes. BSR doesn't.)
    const uint32_t op = c->started[-1],mode = (op >> 6) & 7,source = op & 0x3F;
    const bool isMove = (op >> 12) >= 1 && (op >> 12) <= 3,isLong = mode == 7 && ((op >> 9) & 7) == 1;
    uint32_t pc = CPUGetPC() - 2;
    bool isWrite = c->isWriteFault && (op & 0xFF00) != 0x4200 && (op & 0xFFC0) != 0x40C0; // (CLR, and MOVE from SR, read first.)
    c->isFault = c->isWriteFault = false;c->isTraced = false;
    if (isJump) { pc = ((op & 0xFF00) == 0x6100) ? address : PCOF(c->started);isWrite = false; }
    else if (isMove && !isWrite) pc -= (mode >= 5) ? (isLong ? 4 : 2) : 0;
    else if (isMove && mode == 4) pc += 2;
    else if (isMove && isLong && source >= 0x10 && source != 0x3C) pc -= 2;
    CPUSetSR((sr & ~CPU_SR_T1) | CPU_SR_S);
    if (c->r[15] & 1) { LOG("68000 : halted, an odd stack");c->halted = true;return; }
    _Push32(pc);_Push16(sr);_Push16(op);_Push32(address);
    _Push16((op & 0xFFE0) | (isWrite ? 0 : 0x10) | ((sr & CPU_SR_S) ? 4 : 0) | (isJump ? 2 : 1));
    c->cyc -= 100;
    const uint32_t start = cpuRead32(3 * 4);
    if (start & 1) { LOG("68000 : halted, vector 3 is odd");c->halted = true;return; }
    CPUSetPC(start);
}

//
//      What the instruction did after its address error, it wouldn't have. The address registers are left if they have only been
//      moved on, as by ADD.W (A0)+,D0. Where it had got to with them is from SingleStepTests.
//
static void _Undo(CPUSTATE *c) {
    const uint32_t op = c->started[-1];
    const bool isMove = (op >> 12) >= 1 && (op >> 12) <= 3,isMOVEM = (op & 0xFB80) == 0x4880;
    const bool isPair = ((op & 0xB130) == 0x9100 && (op & 0xC0) != 0xC0) || ((op & 0xF138) == 0xB108 && (op & 0xC0) != 0xC0); // ADDX, SUBX, CMPM
    memcpy(c->r,c->faultRegisters,(isMove || isMOVEM || isPair) ? 64 : 32);
    uint32_t *from = &c->r[8 + (op & 7)],*to = &c->r[8 + ((op >> 9) & 7)];
    const bool isLongMove = (op >> 12) == 2,isDown = (op & 0x38) == 0x20;           // Going down, a long word's low half is first
    if (isMove && c->isWriteFault) {
        if ((op & 0x1C0) == 0x0C0) *to -= isLongMove ? 4 : 2;                       // (An)+ is only moved on after
        if ((op & 0x1C0) == 0x100 && isLongMove) { *to += 2;c->fault += 2; }
    }
    if (isPair && (op & 0xF138) != 0xB108 && (op & 0xC0) == 0x80) { *((*from & 1) ? from : to) += 2;c->fault += 2; }
    if (isMOVEM && c->isWriteFault && isDown && (op & 0x40)) c->fault += 2;
    if (isMOVEM && !c->isWriteFault && (op & 0x38) == 0x18) *from += 2;
}

//
//      A jump out of the memory it was in. An odd address is an address error.
//
uint32_t cpuFar(uint32_t address) {
    if ((address & 1) && cpu.is68000) { cpu.isFault = false;_AddressError(address,true,CPUGetSR());return 0; }
    if (address & 1) { cpuException(3,10,address,address);return 0; }
    CPUSetPC(address);
    return 0;
}

/**
 * @brief      The longer indexed addresses : a base and an index either of which can be missing, displacements of 0, 16
 *             or 32 bits, and an address read from memory in the middle.
 */
uint32_t cpuFullIndex(uint32_t base,uint32_t x) {
    CPUSTATE *c = &cpu;
    uint32_t index = 0,displacement = 0,outer = 0;
    if (x & 0x80) base = 0;
    if (!(x & 0x40)) {
        index = c->r[x >> 12];
        if (!(x & 0x800)) index = (uint32_t)(int32_t)(int16_t)index;
        index <<= (x >> 9) & 3;
    }
    if ((x & 0x30) == 0x20) displacement = (uint32_t)(int32_t)(int16_t)*c->pc++;
    if ((x & 0x30) == 0x30) { displacement = (uint32_t)*c->pc++ << 16;displacement |= *c->pc++; }
    c->cyc -= 4;
    if ((x & 7) == 0) return base + displacement + index;
    if ((x & 3) == 2) outer = (uint32_t)(int32_t)(int16_t)*c->pc++;
    if ((x & 3) == 3) { outer = (uint32_t)*c->pc++ << 16;outer |= *c->pc++; }
    c->cyc -= 6;
    if (x & 4) return cpuRead32(base + displacement) + index + outer;               // The index is after
    return cpuRead32(base + displacement + index) + outer;
}

// *******************************************************************************************
//
//                      The status register, and the other control registers
//
// *******************************************************************************************

uint32_t CPUGetSR(void) {
    const CPUSTATE *c = &cpu;
    return (c->t1 << 15) | (c->t0 << 14) | (c->s << 13) | (c->m << 12) | (c->intMask << 8) | (c->fx << 4) |
           ((c->fn < 0) ? 8 : 0) | ((c->fz == 0) ? 4 : 0) | ((c->fv < 0) ? 2 : 0) | c->fc;
}

static uint32_t *_StackPointer(void) { return (!cpu.s) ? &cpu.usp : (cpu.m) ? &cpu.msp : &cpu.isp; }

void CPUSetSR(uint32_t sr) {
    CPUSTATE *c = &cpu;
    if (c->is68000) sr &= 0xA71F;
    *_StackPointer() = c->r[15];
    c->s = (sr >> 13) & 1;c->m = (sr >> 12) & 1;
    c->r[15] = *_StackPointer();
    c->t1 = (sr >> 15) & 1;c->t0 = (sr >> 14) & 1;
    c->intMask = (sr >> 8) & 7;
    c->fx = (sr >> 4) & 1;c->fn = sr << 28;c->fz = ~sr & 4;c->fv = sr << 30;c->fc = sr & 1;
}

bool cpuGetControl(int n,uint32_t *value) {
    *_StackPointer() = cpu.r[15];
    switch (n) {
        case 0x000: *value = cpu.sfc;break;
        case 0x001: *value = cpu.dfc;break;
        case 0x002: *value = cpu.cacr;break;
        case 0x800: *value = cpu.usp;break;
        case 0x801: *value = cpu.vbr;break;
        case 0x802: *value = cpu.caar;break;
        case 0x803: *value = cpu.msp;break;
        case 0x804: *value = cpu.isp;break;
        default:    return false;                                                   // (A 68030's or 68040's : programs look.)
    }
    return true;
}

static void _CacheCosts(void) { _FetchCosts(); }

bool cpuSetControl(int n,uint32_t value) {
    *_StackPointer() = cpu.r[15];
    switch (n) {
        case 0x000: cpu.sfc = value & 7;break;
        case 0x001: cpu.dfc = value & 7;break;
        case 0x002: cpu.cacr = value & 3;_CacheCosts();break;
        case 0x800: cpu.usp = value;break;
        case 0x801: cpu.vbr = value;break;
        case 0x802: cpu.caar = value;break;
        case 0x803: cpu.msp = value;break;
        case 0x804: cpu.isp = value;break;
        default:    return false;
    }
    cpu.r[15] = *_StackPointer();
    return true;
}

// *******************************************************************************************
//
//                                          Exceptions
//
// *******************************************************************************************


/**
 * @brief      An exception : the frame is pushed, and the PC taken from the vector.
 *
 * @param[in]  format    0 : 4 words. 2 : 6, with the instruction's address. 10 : 16, for an address error
 * @param[in]  pushedPC  The PC in the frame
 */
void cpuException(int vector,int format,uint32_t pushedPC,uint32_t address) {
    if (cpu.is68000 && cpu.isFault) return;                                     // (The address error comes first.)
    const uint32_t sr = CPUGetSR();
    CPUSetSR((sr & ~(CPU_SR_T1 | CPU_SR_T0)) | CPU_SR_S);
    if (cpu.is68000) {                                                              // Only the PC and SR, but for an address error
        if (cpu.r[15] & 1) { LOG("68000 : halted, an odd stack");cpu.halted = true;return; }
        _Push32(pushedPC);_Push16(sr);
        cpu.cyc -= (vector >= 25 && vector < 32) ? 88 : 68;
        const uint32_t start = cpuRead32(vector * 4);
        if (start & 1) { LOG("68000 : halted, vector %d is odd",vector);cpu.halted = true;return; }
        CPUSetPC(start);
        return;
    }
    if (format == 2) _Push32(address);
    if (format == 10) for (int i = 0;i < 6;i++) _Push32(0);
    _Push16((format << 12) | (vector * 4));
    _Push32(pushedPC);
    _Push16(sr);
    cpu.cyc -= 20;
    const uint32_t to = cpuRead32(cpu.vbr + vector * 4);
    if (to & 1) { LOG("68020 : halted, vector %d is odd",vector);cpu.halted = true;return; }
    CPUSetPC(to);
}

/**
 * @brief      RTE, for the frames a 68020 makes.
 */
void cpuReturn(void) {
    if (cpu.is68000) {
        const uint32_t sp = cpu.r[15],sr = cpuRead16(sp),pc = cpuRead32(sp + 2);
        cpu.r[15] = sp + 6;
        CPUSetSR(sr);cpuFar(pc);
        return;
    }
    static const uint8_t sizes[16] = { 8,8,12,0,0,0,0,0,0,20,32,92,0,0,0,0 };       // The rest are a format error
    while (true) {
        const uint32_t sp = cpu.r[15],sr = cpuRead16(sp),pc = cpuRead32(sp + 2),format = cpuRead16(sp + 6) >> 12;
        if (sizes[format] == 0) { cpuException(14,0,CPUGetPC() - 2,0);return; }
        cpu.r[15] = sp + sizes[format];
        CPUSetSR(sr);
        if (format == 1) continue;                                                  // The real one is on the other stack
        cpuFar(pc);
        return;
    }
}

void cpuResetDevices(void) { if (machine->reset != NULL) machine->reset(); }

static bool _Interrupt(void) {
    const uint32_t level = cpu.irqLevel;
    if (level < 7) cpu.nmiTaken = false;
    if (level <= cpu.intMask && (level != 7 || cpu.nmiTaken)) return false;
    if (level == 7) cpu.nmiTaken = true;
    cpu.stopped = false;
    const uint32_t pc = CPUGetPC(),wasMaster = cpu.m;
    cpuException(24 + level,0,pc,0);
    if (wasMaster) {                                                                // Another frame, on the interrupt's stack
        const uint32_t sr = CPUGetSR();
        CPUSetSR(sr & ~CPU_SR_M);
        _Push16(0x1000 | ((24 + level) * 4));_Push32(pc);_Push16(sr);
    }
    cpu.intMask = level;
    return true;
}

// *******************************************************************************************
//
//                                          Long divide
//
// *******************************************************************************************

void cpuDivideLong(uint32_t x,uint32_t divisor) {
    CPUSTATE *c = &cpu;
    uint32_t *dq = &c->r[(x >> 12) & 7],*dr = &c->r[x & 7];
    c->fc = 0;
    uint64_t q,rem;
    if (x & 0x800) {
        const int64_t n = (x & 0x400) ? (int64_t)(((uint64_t)*dr << 32) | *dq) : (int64_t)(int32_t)*dq;
        const int64_t d = (int32_t)divisor;
        if (d == -1 && n == INT64_MIN) { c->fv = -1;return; }
        const int64_t sq = n / d;
        if (sq != (int32_t)sq) { c->fv = -1;return; }
        q = sq;rem = n % d;
    } else {
        const uint64_t n = (x & 0x400) ? (((uint64_t)*dr << 32) | *dq) : *dq;
        q = n / divisor;rem = n % divisor;
        if (q >> 32) { c->fv = -1;return; }
    }
    *dr = (uint32_t)rem;*dq = (uint32_t)q;                                          // (If they are the same, it's the quotient.)
    c->fv = 0;c->fn = (uint32_t)q;c->fz = (uint32_t)q;
}

// *******************************************************************************************
//
//                                      Starting and running
//
// *******************************************************************************************

bool CPUInitialise(const CPUMACHINE *m,uint8_t *chip,uint32_t size) {
    machine = m;chipSize = size;
    memset(&cpu,0,sizeof(cpu));
    cpu.chip = chip;cpu.limit = size;
    cpu.fetchFull = 0;
    cpu.breakAddress[0] = cpu.breakAddress[1] = -1;
    if (nowhere == NULL) {
        nowhere = malloc(0x10000 + 32);
        if (nowhere == NULL) return false;
        for (int i = 0;i < 0x8000 + 16;i++) nowhere[i] = 0x4AFC;
    }
    if (!CPUInitialiseDecoder()) return false;
    cpu.decode = cpuDecode;cpu.handlers = cpuHandlers;cpu.counted = 5;
    return true;
}

/**
 * @brief      Which processor it is, and how much chip RAM there is.
 */
void CPUSetModel(bool is68000,uint32_t size) {
    chipSize = size;
    if (is68000 == cpu.is68000) return;
    cpu.is68000 = is68000;cpu.counted = is68000 ? 0 : 5;cpu.isFault = false;
    cpu.handlers = is68000 ? cpuHandlers000 : cpuHandlers;
    cpuFillDecoder(is68000);
}

void CPUSetPages(int first,int count,uint8_t *read,uint8_t *write) {
    for (int i = 0;i < count;i++) {
        cpu.readPage[first + i] = (read == NULL) ? NULL : read + i * 0x10000;
        cpu.writePage[first + i] = (write == NULL) ? NULL : write + i * 0x10000;
    }
}

void CPUShowChip(bool on) { cpu.limit = on ? chipSize : 0; }

void CPUReset(void) {
    CPUSTATE *c = &cpu;
    memset(c->r,0,sizeof(c->r));
    c->usp = c->isp = c->msp = c->vbr = c->sfc = c->dfc = c->cacr = c->caar = 0;
    c->s = 1;c->m = c->t1 = c->t0 = 0;c->intMask = 7;
    c->isFault = c->isWriteFault = false;
    c->stopped = c->halted = c->nmiTaken = c->isTraced = c->breakHit = false;
    c->fn = c->fv = 0;c->fz = 1;c->fc = c->fx = 0;
    _CacheCosts();
    c->r[15] = c->isp = cpuRead32(0);
    CPUSetPC(cpuRead32(4));
}

void QUICK CPUSetIRQ(int level) { if (cpu.irqLevel != (uint32_t)level) { cpu.irqLevel = level;CPUAttention(); } }

//
//      A 68000 has looked for interrupts before the end of an instruction's last write. So if that is what lets one through
//      (INTENA, usually) the next instruction is done first. Midnight Resistance turns the DMA on with it.
//
void QUICK CPUHoldIRQ(void) { if (cpu.is68000 && cpu.isRunning) cpu.irqWaits = true; }

/**
 * @brief      From the machine, while the CPU runs : come back to the loop below after this instruction.
 */
void QUICK CPUAttention(void) { if (cpu.cyc > 0) { cpu.saved += cpu.cyc;cpu.cyc = 0; } }

int CPUCyclesLeft(void) { return cpu.cyc + cpu.saved; }
void CPUTakeCycles(int cycles) { cpu.cyc -= cycles; }
void QUICK CPUEndSoon(void) { cpu.given -= cpu.cyc + cpu.saved;cpu.cyc = 0;cpu.saved = 0; }

//
//      T0 traces an instruction that goes somewhere, or that writes the status register (or a control register).
//
static bool _IsFlow(uint32_t from,uint32_t op) {
    if ((op & 0xFFC0) == 0x46C0 || op == 0x007C || op == 0x027C || op == 0x0A7C || op == 0x4E7B || op == 0x4E72) return true;
    char text[96];
    return ((CPUGetPC() ^ (from + CPUDisassemble(from,CPUPeek16,text))) & CPU_ADDRESS) != 0;
}

/**
 * @brief      Run for at least so many cycles.
 *
 * @return     How many it was
 */
#ifdef CPU_DEBUGGER
#include "../debugger/cpu_debugger.h"
int CPUExecute(int cycles) { return DBGExecute(cycles); }
int QUICK CPUExecuteInstructions(int cycles) {
#else
int QUICK CPUExecute(int cycles) {
#endif
    CPUSTATE *c = &cpu;
    c->cyc = c->given = cycles;c->saved = 0;
    const bool breaks = (c->breakAddress[0] & c->breakAddress[1]) != -1;
    c->breakHit = false;c->isRunning = true;
    if (UNLIKELY((uintptr_t)c->pc - c->pcBase - c->codeStart >= c->codeSize)) CPUSetPC(CPUGetPC()); // It ran off the end of its memory
    while (c->cyc > 0) {
        if (UNLIKELY(c->halted)) { c->cyc = 0;break; }
        if (UNLIKELY(c->irqLevel > c->intMask || c->irqLevel == 7 || c->nmiTaken)) {
            if (c->irqWaits && !c->stopped) { c->saved += c->cyc - 1;c->cyc = 1; } else _Interrupt();
        }
        c->irqWaits = false;
        if (c->stopped) { c->cyc = 0;break; }
        if (UNLIKELY(breaks)) {
            const int32_t pc = CPUGetPC() & CPU_ADDRESS;
            if (pc == c->breakAddress[0] || pc == c->breakAddress[1]) { c->breakHit = true;break; }
        }
        const bool trace = (c->t1 | c->t0) != 0,isAll = c->t1;
        const uint32_t from = CPUGetPC();
        if (UNLIKELY(trace || breaks)) { c->isTraced = trace;c->saved += c->cyc - 1;c->cyc = 1; } // One instruction
        const uint32_t op = *c->pc++;
        c->started = c->pc;
        ((const CPUHANDLER *)c->handlers)[cpuDecode[op]](op,c,c->pc,c->cyc);
        if (UNLIKELY(c->saved != 0)) { c->cyc += c->saved;c->saved = 0; }
        if (UNLIKELY(c->isFault)) { _Undo(c);_AddressError(c->fault,false,c->faultSR);continue; }
        if (UNLIKELY(trace && c->isTraced && (isAll || _IsFlow(from,op)))) { c->stopped = false;cpuException(9,2,CPUGetPC(),from); }
    }
    c->isRunning = false;
    const int done = c->given - c->cyc;
    c->totalCycles += done;
    return done;
}
