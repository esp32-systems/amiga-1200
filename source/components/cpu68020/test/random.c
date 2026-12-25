// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      random.c
//      Purpose :   Random 68020 programs, run by ours and by Musashi, and compared after each instruction.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      random <runs> <seed> [<run to show>] [68000]
//
//      With 68000 it is that processor, and the cycles are compared too, as Musashi has them right for it.
//
//      Every address is the same 64K, over and over, so all of memory can be compared each time. Half the runs have
//      it as chip RAM, and half as pages, so both ways of reaching it are tried.
//

#define _GNU_SOURCE
#include <sys/mman.h>
#include <unistd.h>
#include <stdarg.h>
#include "cpu_module.h"
#include "cpu_module_local.h"
#include "musashi.h"

#define SIZE        (0x10000)
#define CODE        (0x4000)
#define CODESIZE    (0x800)
#define HANDLERS    (0x400)
#define STEPS       (200)
#define MAXFAIL     (12)

static uint8_t *ours,*theirs;
static uint64_t seed;
static bool is68000 = false;

void COMPrint(char *format,...) { }                                                 // (The core's log)

static uint32_t _Random(void) {                                                     // xorshift64*
    seed ^= seed >> 12;seed ^= seed << 25;seed ^= seed >> 27;
    return (uint32_t)((seed * 0x2545F4914F6CDD1DULL) >> 32);
}
static bool _Chance(int percent) { return (int)(_Random() % 100) < percent; }

static uint32_t _Read(uint32_t a,int size) { fprintf(stderr,"No memory at %X ?\n",a);exit(1); }
static void _Write(uint32_t a,uint32_t d,int size) { fprintf(stderr,"No memory at %X ?\n",a);exit(1); }
static const CPUMACHINE machine = { _Read,_Write,NULL,NULL };

static void _Poke16(uint32_t a,uint32_t d) { *(uint16_t *)(ours + (a & 0xFFFE)) = d;*(uint16_t *)(theirs + (a & 0xFFFE)) = d; }

static uint16_t _Opcode(void) {
    while (true) {
        const uint16_t op = _Random();
        if (cpuDecode[op] != 0 || _Chance(1)) return op;
    }
}

static uint32_t _Value(void) {
    static const uint32_t special[] = { 0,1,0xFFFFFFFF,0x80000000,0x7FFFFFFF,0x8000,0x7FFF,0x80,0x7F,0xFF,0xFFFF };
    return _Chance(30) ? special[_Random() % 11] : _Chance(40) ? (_Random() & 0xFF) : _Random();
}

static void _NewRun(MUSSTATE *s) {
    memset(s,0,sizeof(*s));
    for (int i = 0;i < SIZE;i += 2) if (i < CODE || i >= CODE + CODESIZE) { if (_Chance(2)) _Poke16(i,_Random()); }
    for (int i = 0;i < CODESIZE;i += 2) _Poke16(CODE + i,_Opcode());
    for (int v = 0;v < 256;v++) {                                                   // Each handler is an RTE
        _Poke16(v * 4,_Random() & 0xFF);_Poke16(v * 4 + 2,HANDLERS + v * 4);
        _Poke16(HANDLERS + v * 4,0x4E73);
    }
    for (int i = 0;i < 8;i++) s->r[i] = _Value();
    for (int i = 8;i < 16;i++) s->r[i] = (_Random() & 0xFFFFFF) & (_Chance(80) ? ~1u : ~0u);
    s->usp = _Random() & 0xFFFFFE;s->isp = _Random() & 0xFFFFFE;s->msp = _Random() & 0xFFFFFE;
    s->sr = (_Chance(70) ? 0x2000 : 0) | (_Chance(15) ? 0x1000 : 0) | (_Chance(5) ? 0x8000 : 0) | ((_Random() & 7) << 8) | (_Random() & 0x1F);
    if (is68000) { s->sr &= 0xA71F;s->msp = 0; }
    if (!(s->sr & 0x2000)) s->sr &= ~0x1000;
    if (s->sr & 0x2000) { if (s->sr & 0x1000) s->r[15] = s->msp; else s->r[15] = s->isp; } else s->r[15] = s->usp;
    s->pc = CODE;
}

static void _SetOurs(const MUSSTATE *s) {
    CPUSetSR(s->sr);
    cpu.usp = s->usp;cpu.isp = s->isp;cpu.msp = s->msp;
    for (int i = 0;i < 16;i++) cpu.r[i] = s->r[i];
    cpu.vbr = s->vbr;cpu.cacr = s->cacr;cpu.caar = s->caar;cpu.sfc = s->sfc;cpu.dfc = s->dfc;
    cpu.stopped = s->stopped;cpu.halted = false;cpu.nmiTaken = false;cpu.irqLevel = 0;
    CPUSetPC(s->pc);
}

static void _GetOurs(MUSSTATE *s) {
    for (int i = 0;i < 16;i++) s->r[i] = cpu.r[i];
    s->sr = CPUGetSR();s->pc = CPUGetPC();
    s->usp = (s->sr & 0x2000) ? cpu.usp : cpu.r[15];
    s->isp = ((s->sr & 0x3000) == 0x2000) ? cpu.r[15] : cpu.isp;
    s->msp = ((s->sr & 0x3000) == 0x3000) ? cpu.r[15] : cpu.msp;
    s->vbr = cpu.vbr;s->cacr = cpu.cacr;s->caar = cpu.caar;s->sfc = cpu.sfc;s->dfc = cpu.dfc;
    s->stopped = cpu.stopped;
}

static bool _Is(const char *name,const char *start) { return strncmp(name,start,strlen(start)) == 0; }

/**
 * @brief      The flags Motorola leaves undefined : those can differ.
 */
static uint32_t _Undefined(const char *name,uint32_t sr,uint32_t was) {
    if (_Is(name,"ABCD") || _Is(name,"SBCD") || _Is(name,"NBCD")) return 0x0A;      // N, V
    if (_Is(name,"DIV")) return ((sr & 2) || CPUGetPC() == HANDLERS + 20) ? 0x0D : 0;
    if (_Is(name,"CHK2")) return 0x0A;
    if (_Is(name,"CHK")) return 0x0F;
    return 0;
}

/**
 * @brief      ABCD, SBCD and NBCD with a digit over 9 : undefined. (SingleStepTests, which are from another emulator,
 *             agree with ours : see single.c.)
 */
static bool _BadDigits(uint32_t v) { return (v & 15) > 9 || ((v >> 4) & 15) > 9; }

static uint32_t b32(const MUSSTATE *b,uint16_t op) { return b->r[(op >> 9) & 7]; }  // Dx

static bool _BadBCD(const char *name,uint16_t op,const MUSSTATE *b) {
    if (_Is(name,"NBCD")) return true;                                              // (Tried in full by _TryBCD.)
    if (!_Is(name,"ABCD") && !_Is(name,"SBCD")) return false;
    const int x = (op >> 9) & 7,y = op & 7;
    if (!(op & 8)) return _BadDigits(b->r[x]) || _BadDigits(b->r[y]);
    return true;
}

/**
 * @brief      Every sum of two BCD numbers, against arithmetic.
 */
static int _TryBCD(void) {
    int bad = 0;
    for (int kind = 0;kind < 3;kind++) for (int a = 0;a < 100;a++) for (int b = 0;b < ((kind == 2) ? 1 : 100);b++) for (int x = 0;x < 2;x++) {
        MUSSTATE s,o;
        memset(&s,0,sizeof(s));
        s.sr = 0x2700 | (x ? 0x14 : 4);s.pc = CODE;s.r[15] = 0x8000;
        s.r[0] = 0x12345600 | ((a / 10) << 4) | (a % 10);s.r[1] = 0x9ABCDE00 | ((b / 10) << 4) | (b % 10);
        _Poke16(CODE,(kind == 0) ? 0xC300 : (kind == 1) ? 0x8300 : 0x4800);         // abcd d0,d1 ; sbcd d0,d1 ; nbcd d0
        _SetOurs(&s);CPUExecute(1);_GetOurs(&o);
        int v = (kind == 0) ? b + a + x : (kind == 1) ? b - a - x : -a - x;
        const int carry = v < 0 || v > 99;
        v = (v + 100) % 100;
        const uint32_t want = ((kind == 2) ? 0x12345600 : 0x9ABCDE00) | ((v / 10) << 4) | (v % 10);
        if (o.r[(kind == 2) ? 0 : 1] != want || (o.sr & 0x15) != (uint32_t)(carry * 0x11 + ((v == 0) ? 4 : 0))) bad++;
    }
    return bad;
}

static const char *regNames[] = { "D0","D1","D2","D3","D4","D5","D6","D7","A0","A1","A2","A3","A4","A5","A6","A7",
                                  "USP","ISP","MSP","SR","PC","VBR","CACR","CAAR","SFC","DFC" };

static int _Compare(const MUSSTATE *o,const MUSSTATE *m,uint32_t undefined,bool show) {
    int count = 0;
    for (int i = 0;i < 26;i++) {
        uint32_t a = ((const uint32_t *)o)[i],b = ((const uint32_t *)m)[i];
        if (i == 19) { a &= ~undefined;b &= ~undefined; }
        if (i == 20) { a &= 0xFFFFFF;b &= 0xFFFFFF; }                               // (The PC : Musashi keeps the top byte.)
        if (a != b) { count++;if (show) printf("    %s is %08X, Musashi's %08X\n",regNames[i],a,b); }
    }
    if (o->stopped != m->stopped) { count++;if (show) printf("    Stopped %d, Musashi %d\n",o->stopped,m->stopped); }
    if (memcmp(ours,theirs,SIZE) != 0) {
        for (int i = 0,n = 0;i < SIZE;i += 2) {
            const uint16_t a = *(uint16_t *)(ours + i),b = *(uint16_t *)(theirs + i);
            if (a == b) continue;
            count++;
            if (show && n++ < 6) printf("    Memory %04X is %04X, Musashi's %04X\n",i,a,b);
        }
    }
    return count;
}

int main(int argc,char *argv[]) {
    const long runs = (argc > 1) ? atol(argv[1]) : 1000;
    const long first = (argc > 2) ? atol(argv[2]) : 1,showRun = (argc > 3) ? atol(argv[3]) : -1;
    const int fd = memfd_create("memory",0);
    if (fd < 0 || ftruncate(fd,SIZE) != 0) return 2;
    uint8_t *all = mmap(NULL,0x1020000,PROT_NONE,MAP_PRIVATE | MAP_ANONYMOUS,-1,0);
    for (int i = 0;i < 0x102;i++) if (mmap(all + i * SIZE,SIZE,PROT_READ | PROT_WRITE,MAP_SHARED | MAP_FIXED,fd,0) == MAP_FAILED) return 2;
    ours = all;theirs = malloc(SIZE);
    if (!CPUInitialise(&machine,all,0x200000)) return 2;
    CPUSetPages(0,256,all,all);
    is68000 = argc > 4 && strcmp(argv[4],"68000") == 0;
    CPUSetModel(is68000,0x200000);
    MUSInitialise(theirs,is68000);
    const int badBCD = _TryBCD();
    if (badBCD != 0) { printf("BCD : %d sums are wrong, 1 failures\n",badBCD);return 1; }
    long instructions = 0,failures = 0,skipped = 0,interrupts = 0,odd = 0;
    static long tried[2048],wrong[2048];
    static int ourTime[2048],theirTime[2048];
    for (long run = 0;run < runs && failures < MAXFAIL;run++) {
        seed = (first * 1000003 + run) * 0x9E3779B97F4A7C15ULL + 1;
        for (int i = 0;i < 8;i++) _Random();
        MUSSTATE before,o,m;
        memcpy(theirs,ours,SIZE);
        CPUShowChip(run & 1);
        _NewRun(&before);
        _SetOurs(&before);MUSSetState(&before);
        for (int step = 0;step < STEPS;step++) {
            _GetOurs(&before);
            const uint16_t op = CPUPeek16(before.pc);
            const uint16_t second = CPUPeek16(before.pc + 2);
            const char *name = before.stopped ? "stopped" : CPUInstructionName(op);
            if (name == NULL) name = "illegal";
            char text[160] = "";
            if (run == showRun || failures < MAXFAIL) CPUDisassemble(before.pc,CPUPeek16,text);
            if (run == showRun) printf("%3d %06X %04X %-34s SR %04X\n",step,(unsigned)before.pc,op,text,(unsigned)before.sr);
            //
            //      Musashi has no RTE from the 68020's frames 9, A and B. (A throwaway, 1, can have one after it.)
            //
            uint16_t frame[8];
            for (int i = 0;i < 8;i++) frame[i] = CPUPeek16(before.r[15] + i * 2);
            const int kind = ours[((before.r[15] + 6) & 0xFFFF) ^ 1] >> 4;          // (A7 can be odd.)
            const bool isLong = kind == 1 || kind == 9 || kind == 10 || kind == 11;
            const int irq = _Chance(2) ? 1 + _Random() % 6 : 0;
            cpu.irqLevel = irq;
            const int cycles = CPUExecute(1);
            cpu.irqLevel = 0;
            const int musCycles = MUSStep(irq);
            instructions++;tried[cpuDecode[op]]++;
            if (irq > (int)((before.sr >> 8) & 7)) interrupts++;
            _GetOurs(&o);MUSGetState(&m);
            if (is68000 && ((o.isp - before.isp) & 0xFFFFFF) >= 0xFFFFE0 && m.isp == before.isp && ((before.isp - o.isp) & 0xFFFFFF) >= 14) { odd++;break; }
            if (cpu.halted || (CPUGetPC() & 0xFFFF) == HANDLERS + 12 || (m.pc & 1)) { odd++;break; } // Musashi has no address errors here
            if (musInterrupted) break;                                              // (It looks after, and we look before.)
            //
            //      What Musashi doesn't do as a 68020 does : each is from Motorola's manual.
            //
            bool skip = (op >> 12) == 0xF || (before.sr & 0xC000) != 0 || (o.sr & 0xC000) != 0;
            if (skip) { skipped++;break; }
            //      (PACK and UNPK with A7 : Musashi moves it by 2 for each byte. Ours reads or writes a word. CALLM and RTM
            //      are illegal in ours, as on a 68030 : nothing uses them.)
            const bool isPackA7 = (_Is(name,"PACK") || _Is(name,"UNPK")) && (op & 8) && ((op & 7) == 7 || ((op >> 9) & 7) == 7);
            //
            //      Motorola's manual is with ours : a bad frame's PC is the RTE's, CHK2 of An is all 32 bits, MOVEM -(An)
            //      stores An already decremented (68020), and BFFFO adds to the whole offset.
            //
            const uint16_t ext = second;
            const bool isManual = (op == 0x4E73 && (o.pc & 0xFFFF) == HANDLERS + 14 * 4) || (_Is(name,"CHK2") && (ext & 0x8000)) ||
                (!is68000 && (op & 0xFFB8) == 0x48A0 && (ext & (0x80 >> (op & 7)))) || ((op & 0xFFF8) == 0xEDC0 && (ext & 0x800));
            //
            //      The PC's top byte isn't kept by ours : there are only 24 address lines. So it may be missing on the stack.
            //
            for (int i = 0;i < 16;i++) {
                uint8_t *x = ours + (((o.r[15] + i) & 0xFFFF) ^ 1),*y = theirs + (((o.r[15] + i) & 0xFFFF) ^ 1);
                if (*x != *y && *x == 0) *y = *x;
            }
            //
            //      Musashi's own : it says $80000000 / -1 is 0, and not an overflow. It doesn't extend the sign of CHK2's bounds
            //      when they are relative to the PC. Motorola : CAS2 with one register for both gets the first operand.
            //
            const bool isMusashi = ((op & 0xF1C0) == 0x81C0 && b32(&before,op) == 0x80000000) ||
                (op == 0x4E73 && isLong) || (_Is(name,"CHK2") && (op & 0x3F) >= 0x3A) ||
                (_Is(name,"CAS2") && ((second ^ CPUPeek16(before.pc + 4)) & 7) == 0) || (before.pc & 0xFFFFFF) > 0xFFF000 || (o.pc & 0xFFFFFF) > 0xFFF000;
            if (isManual || isMusashi || (op & 0xFFC0) == 0x06C0 || isPackA7 || _BadBCD(name,op,&before)) { skipped++;break; }
            const uint32_t undefined = _Undefined(name,o.sr,before.sr);
            if (_Compare(&o,&m,undefined,false) != 0) {
                printf("Run %ld, step %d : %s, %04X %04X %04X at %06X, SR %04X, IRQ %d, %s\n",run,step,text,op,CPUPeek16(before.pc + 2),
                       CPUPeek16(before.pc + 4),(unsigned)before.pc,(unsigned)before.sr,irq,(run & 1) ? "chip" : "pages");
                _Compare(&o,&m,undefined,true);
                if (op == 0x4E73) {
                    printf("    Frame at %06X :",(unsigned)before.r[15]);
                    for (int i = 0;i < 8;i++) printf(" %04X",frame[i]);
                    printf("\n");
                }
                failures++;
                break;
            }
            const uint32_t to = o.pc & 0xFFFF;                                      // (Not those that ended in an exception)
            if (is68000 && !before.stopped && cycles != musCycles * 2 && !(to >= HANDLERS && to < HANDLERS + 0x400) && op != 0x4E72 && op != 0x4E70) {
                const int h = cpuDecode[op];
                wrong[h]++;ourTime[h] = cycles / 2;theirTime[h] = musCycles;
            }
            if (undefined != 0) { MUSSetState(&o); }
        }
    }
    const char *last = "";                                                          // Those with other times, a line for each kind
    for (int h = 1;h < 2048 && is68000;h++) if (wrong[h] != 0) {
        const char *name = cpuNames[cpuHandlerNames[h]];char form[96] = "";for (int i = 0;i < cpuPatternCount;i++) if (cpuPatterns[i].handler == h) snprintf(form,sizeof(form),"%04X",cpuPatterns[i].match);
        if (strncmp(name,"DIV",3) == 0 || strcmp(name,last) == 0) continue;
        printf("Time : %-10s %s %d, Musashi's %d (%ld of %ld)\n",name,form,ourTime[h],theirTime[h],wrong[h],tried[h]);last = name;
    }
    int never = 0;
    for (int i = 0;i < cpuPatternCount;i++) if ((!is68000 || cpuPatterns[i].is68000) && tried[cpuPatterns[i].handler] == 0) never++;
    printf("%ld instructions, %ld interrupts, %ld ended at an odd address, %ld skipped, %d of %d handlers never tried, %ld failures\n",
           instructions,interrupts,odd,skipped,never,cpuPatternCount,failures);
    return failures != 0;
}
