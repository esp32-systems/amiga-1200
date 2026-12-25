// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_execute.h
//      Purpose :   What the generated handlers are written with. Only for src/cpu_core.c.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each handler ends by going to the next one (NEXT), as a jump and not a call. The opcode, the state, the PC (in
//      the host's memory) and the cycles left are its arguments, so they stay in registers.
//
//      A handler mustn't call anything in the ordinary way, unless it is a slow one : its registers would then have to
//      be saved each time it is run, for something that is rare. On the board the slow paths are called through a few
//      lines of assembler (cpu_slow.S) which keep every register.
//
//      Flags : N and V are the top bits of fn and fv, and Z is that fz is 0. So bytes and words are moved to the top of
//      a register before they are added, and the carry is then the 32 bit one.
//

#pragma once

#define LIKELY(x)           __builtin_expect(!!(x),1)
#define UNLIKELY(x)         __builtin_expect(!!(x),0)

typedef uint8_t __attribute__((may_alias)) BYTE8;
typedef uint16_t __attribute__((may_alias)) WORD16;

#define DREG(n)             c->r[n]
#define AREG(n)             c->r[8+(n)]
#define DREG8(n)            (*(BYTE8 *)&c->r[n])                                    // (Both hosts are little endian.)
#define DREG16(n)           (*(WORD16 *)&c->r[n])

#define PCOF(p)             ((uint32_t)((uintptr_t)(p) - c->pcBase))                // The 68020's address of it
#define F16()               (*pc++)
#define F32()               ({ uint32_t _h = *pc++;(_h << 16) | *pc++; })

// *******************************************************************************************
//
//                                      The slow paths
//
// *******************************************************************************************

uint32_t cpuRead8(uint32_t a);uint32_t cpuRead16(uint32_t a);uint32_t cpuRead32(uint32_t a);
void cpuWrite8(uint32_t a,uint32_t d);void cpuWrite16(uint32_t a,uint32_t d);void cpuWrite32(uint32_t a,uint32_t d);
uint32_t cpuFar(uint32_t address);                                                  // Sets pc, for somewhere else
uint32_t cpuFullIndex(uint32_t base,uint32_t extension);                            // The 68020's longer kind

#ifdef __riscv
//
//      (Not t1 : "call t0" to somewhere far off uses that for the address.)
//
#define _SLOW(name,a,d) ({ register uint32_t _t2 __asm__("t2") = (a);register uint32_t _t3 __asm__("t3") = (d); \
                           __asm__ volatile ("call t0," name "_keep" : "+r"(_t2) : "r"(_t3) : "t0","t1","memory");_t2; })
#define SLOW1(f,a)          _SLOW(#f,a,0)
#define SLOW2(f,a,d)        _SLOW(#f,a,d)
#else
#define SLOW1(f,a)          f(a)
#define SLOW2(f,a,d)        f(a,d)
#endif

// *******************************************************************************************
//
//                                          Memory
//
// *******************************************************************************************

#ifdef CPU_68000
#define LONGS               (2)                                                     // How many times it uses the bus for one
#else
#define LONGS               (1)
#endif

#define RD8(address)  ({ uint32_t _a = (address),_v; \
    if (LIKELY(_a < c->limit)) { _v = *(BYTE8 *)(c->chip + (_a ^ 1));cyc -= c->chipWait; } \
    else { c->cyc = cyc;_v = SLOW1(cpuRead8,_a);cyc = c->cyc; } _v; })
#define RD16(address) ({ uint32_t _a = (address),_v; \
    if (LIKELY(_a < c->limit && !(_a & 1))) { _v = *(WORD16 *)(c->chip + _a);cyc -= c->chipWait; } \
    else { c->cyc = cyc;_v = SLOW1(cpuRead16,_a);cyc = c->cyc; } _v; })
#define RD32(address) ({ uint32_t _a = (address),_v; \
    if (LIKELY(_a < c->limit && !(_a & 1))) { const WORD16 *_p = (WORD16 *)(c->chip + _a); \
        _v = ((uint32_t)_p[0] << 16) | _p[1];cyc -= LONGS * c->chipWait; } \
    else { c->cyc = cyc;_v = SLOW1(cpuRead32,_a);cyc = c->cyc; } _v; })
//
//      A 68000 reads first even when it is only going to write. ICR, for one, is cleared by that : 1943's keyboard does it.
//
#ifdef CPU_68000
#define FIRST(bits) ((void)RD##bits(ea))
#else
#define FIRST(bits)
#endif

#define WR8(address,data)  { uint32_t _a = (address),_d = (data); \
    if (LIKELY(_a < c->limit)) { *(BYTE8 *)(c->chip + (_a ^ 1)) = _d;cyc -= c->chipWriteWait; } \
    else { c->cyc = cyc;(void)SLOW2(cpuWrite8,_a,_d);cyc = c->cyc; } }
#define WR16(address,data) { uint32_t _a = (address),_d = (data); \
    if (LIKELY(_a < c->limit && !(_a & 1))) { *(WORD16 *)(c->chip + _a) = _d;cyc -= c->chipWriteWait; } \
    else { c->cyc = cyc;(void)SLOW2(cpuWrite16,_a,_d);cyc = c->cyc; } }
#define WR32(address,data) { uint32_t _a = (address),_d = (data); \
    if (LIKELY(_a < c->limit && !(_a & 1))) { WORD16 *_p = (WORD16 *)(c->chip + _a); \
        _p[0] = _d >> 16;_p[1] = _d;cyc -= LONGS * c->chipWriteWait; } \
    else { c->cyc = cyc;(void)SLOW2(cpuWrite32,_a,_d);cyc = c->cyc; } }

#define BSTEP(r)            (((r) == 7) ? 2 : 1)                                    // (A7)+ and -(A7) bytes move 2

//
//      (d8,An,Xn), and all the 68020's longer forms if bit 8 is set. b is worked out before the extension is read.
//
#ifdef CPU_68000
#define INDEX(b) ({ uint32_t _b = (b),_x = F16(),_i = c->r[_x >> 12]; \
    if (!(_x & 0x800)) _i = (uint32_t)(int32_t)(int16_t)_i; \
    _b + _i + (uint32_t)(int32_t)(int8_t)_x; })                                     // (It ignores the other bits.)
#else
#define INDEX(b) ({ uint32_t _b = (b),_x = F16(),_e; \
    if (LIKELY(!(_x & 0x100))) { \
        uint32_t _i = c->r[_x >> 12];if (!(_x & 0x800)) _i = (uint32_t)(int32_t)(int16_t)_i; \
        _e = _b + (_i << ((_x >> 9) & 3)) + (uint32_t)(int32_t)(int8_t)_x; \
    } else { c->cyc = cyc;c->pc = pc;_e = SLOW2(cpuFullIndex,_b,_x);pc = c->pc;cyc = c->cyc; } _e; })
#endif

// *******************************************************************************************
//
//                                      Going to the next
//
// *******************************************************************************************

#define LEAVE()             { c->pc = pc;c->cyc = cyc;return; }                     // To CPUExecute()

#if defined(__clang__) || (defined(__GNUC__) && __GNUC__ >= 15 && !defined(__riscv))
#define TAIL                __attribute__((musttail)) return
#else
#define TAIL                return
#endif

//
//      TAKE has the 68020's cycles, and the 68000's. Those are twice as long, and the time is kept in the 68020's.
//
#ifdef CPU_68000
#define TAKE(cycles,old)    (cyc -= (old) * 2)
#define PREDECREMENT(n)     (0)                                                     // MOVEM : An is stored as it was
#else
#define TAKE(cycles,old)    (cyc -= (cycles))
#define PREDECREMENT(n)     (n)
#endif

#define NEXT(cycles,words,old) { TAKE(cycles,old);cyc -= (words) * c->fetchCost; \
                              if (UNLIKELY(cyc <= 0)) LEAVE(); \
                              op = *pc++;STARTED(); \
                              TAIL ((const CPUHANDLER *)c->handlers)[c->decode[op]](op,c,pc,cyc); }

#ifdef CPU_68000
#define STARTED()   c->started = pc                                                 // An address error has to know
#else
#define STARTED()
#endif

//
//      Jump to an address, anywhere. It isn't in the loop any more, if it was.
//
#define GOTO(address) { uint32_t _t = (address); \
    if (LIKELY(_t - c->codeStart < c->codeSize && !(_t & 1))) pc = (const uint16_t *)(c->pcBase + _t); \
    else { c->cyc = cyc;c->pc = pc;(void)SLOW1(cpuFar,_t);pc = c->pc;cyc = c->cyc; } }
#ifdef CPU_68000
#define JUMP(address)       { GOTO(address);cyc -= 2 * c->fetchCost; }
#define BRANCH(address)     JUMP(address)
#define ENDLOOP(displacement)
#else
#define JUMP(address) { GOTO(address);if (pc < c->loopFrom || pc >= c->loopTo) c->fetchCost = c->fetchFull;cyc -= 2 * c->fetchCost; }
//
//      A branch that is taken : a short one backwards is a loop, which the cache holds. The cache is 256 bytes, so while in a
//      loop anything it calls or goes to in the 256 from its start is taken to be there too.
//
#define BRANCH(address) { const uint16_t *_was = pc;GOTO(address); \
    if (pc < _was && _was - pc <= 126) { c->fetchCost = c->fetchLoop;c->loopFrom = pc;c->loopTo = pc + 128; } \
    else if (pc < c->loopFrom || pc >= c->loopTo) c->fetchCost = c->fetchFull; \
    cyc -= 2 * c->fetchCost; }                                                      // (What it had read ahead is no use.)
#define ENDLOOP(displacement) { if ((displacement) < 0) c->fetchCost = c->fetchFull; } // One not taken
#endif

// *******************************************************************************************
//
//                                  Exceptions : slow, so called
//
// *******************************************************************************************

void cpuException(int vector,int format,uint32_t pushedPC,uint32_t address);        // Sets c->pc

#define EXCEPTION(vector,format,pushed,address) { c->cyc = cyc;c->pc = pc; \
                              cpuException(vector,format,pushed,address);pc = c->pc;cyc = c->cyc; }
#define PRIVILEGED()        if (UNLIKELY(!c->s)) { EXCEPTION(8,0,PCOF(pc - 1),0);c->isTraced = false;cyc -= 20;LEAVE(); }

#ifdef CPU_68000
#define PRIVILEGED10()                                                              // Only from the 68010 on
#else
#define PRIVILEGED10()      PRIVILEGED()
#endif

#define PUSH32(v)           { uint32_t _p32 = (v);c->r[15] -= 4;WR32(c->r[15],_p32); }

// *******************************************************************************************
//
//                                          Flags
//
// *******************************************************************************************

#define LOGIC(top)          { uint32_t _r = (top);c->fn = _r;c->fz = _r;c->fv = 0;c->fc = 0; }

#define ADD(S,D) ({ uint32_t _s = (S),_d = (D),_r = _s + _d;c->fc = c->fx = _r < _s; \
                    c->fv = (_s ^ _r) & (_d ^ _r);c->fn = _r;c->fz = _r;_r; })
#define SUB(S,D) ({ uint32_t _s = (S),_d = (D),_r = _d - _s;c->fc = c->fx = _d < _s; \
                    c->fv = (_s ^ _d) & (_r ^ _d);c->fn = _r;c->fz = _r;_r; })
#define CMP(S,D)  { uint32_t _s = (S),_d = (D),_r = _d - _s;c->fc = _d < _s; \
                    c->fv = (_s ^ _d) & (_r ^ _d);c->fn = _r;c->fz = _r; }
//
//      With X, which is added at the bottom of the size. Z is only ever cleared.
//
#define ADDX(S,D,shift) ({ uint32_t _s = (S),_d = (D),_t = _s + _d,_r = _t + (c->fx << (shift)); \
                    c->fc = c->fx = (_t < _s) | (_r < _t); \
                    c->fv = (_s ^ _r) & (_d ^ _r);c->fn = _r;c->fz |= _r;_r; })
#define SUBX(S,D,shift) ({ uint32_t _s = (S),_d = (D),_t = _d - _s,_r = _t - (c->fx << (shift)); \
                    c->fc = c->fx = (_d < _s) | (_t < _r); \
                    c->fv = (_s ^ _d) & (_r ^ _d);c->fn = _r;c->fz |= _r;_r; })

#include "cpu_operations.h"
