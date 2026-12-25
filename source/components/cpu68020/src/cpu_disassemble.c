// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_disassemble.c
//      Purpose :   68020 disassembler, from each handler's format (scripts/generate.py).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"
#include <stdarg.h>

typedef struct _Disassembly {
    uint32_t start;                                                                 // The instruction's address
    uint32_t next;                                                                  // The next word to read
    uint16_t op;                                                                    // The opcode
    uint16_t mask;                                                                  // MOVEM's register mask
    uint16_t (*read16)(uint32_t);
    char *out;                                                                      // Where the text goes
} DISASSEMBLY;

static uint32_t _Word(DISASSEMBLY *d) {
    uint32_t w = d->read16(d->next & 0xFFFFFF);
    d->next += 2;
    return w;
}

static void _Out(DISASSEMBLY *d,const char *format,...) {
    va_list args;
    va_start(args,format);
    d->out += vsprintf(d->out,format,args);
    va_end(args);
}

static void _Signed(DISASSEMBLY *d,int32_t n) {                                     // -$12 or $12
    if (n < 0) _Out(d,"-$%X",(unsigned)-n); else _Out(d,"$%X",(unsigned)n);
}

static void _Immediate(DISASSEMBLY *d,char size) {
    if (size == 'b') _Out(d,"#$%02X",_Word(d) & 0xFF);
    if (size == 'w') _Out(d,"#$%04X",_Word(d));
    if (size == 'l') { uint32_t h = _Word(d);_Out(d,"#$%08X",(h << 16) | _Word(d)); }
}

static int32_t _Displacement(DISASSEMBLY *d,int size) {                             // 1 none, 2 a word, 3 a long
    if (size == 2) return (int16_t)_Word(d);
    if (size != 3) return 0;
    const uint32_t h = _Word(d);
    return (int32_t)((h << 16) | _Word(d));
}

//
//      (d8,An,Xn.L*4) and (d8,PC,Xn) : the extension word gives the index register, its size and scale, and the
//      displacement. Or it is the full one : a base and an index that can each be missing, longer displacements, and
//      perhaps through memory, in [].
//
static void _Indexed(DISASSEMBLY *d,int reg) {
    static const char *scales[] = { "","*2","*4","*8" };
    const uint32_t base = d->next,ext = _Word(d);
    char index[16];
    sprintf(index,"%c%d.%c%s",(ext & 0x8000) ? 'A' : 'D',(int)(ext >> 12) & 7,(ext & 0x0800) ? 'L' : 'W',scales[(ext >> 9) & 3]);
    if (!(ext & 0x100)) {
        _Out(d,"(");
        if (reg < 0) _Out(d,"$%06X,PC",(base + (int8_t)ext) & 0xFFFFFF); else { _Signed(d,(int8_t)ext);_Out(d,",A%d",reg); }
        _Out(d,",%s)",index);
        return;
    }
    const bool hasBase = !(ext & 0x80),hasIndex = !(ext & 0x40),isMemory = (ext & 7) != 0,isAfter = (ext & 4) != 0;
    const int32_t inner = _Displacement(d,(ext >> 4) & 3);
    _Out(d,isMemory ? "([" : "(");
    if (reg < 0 && hasBase) _Out(d,"$%06X,PC",(base + inner) & 0xFFFFFF);
    else { _Signed(d,inner);if (reg < 0) _Out(d,",ZPC"); else if (hasBase) _Out(d,",A%d",reg); }
    if (hasIndex && !(isMemory && isAfter)) _Out(d,",%s",index);
    if (isMemory) {
        _Out(d,"]");
        if (hasIndex && isAfter) _Out(d,",%s",index);
        if ((ext & 3) >= 2) { _Out(d,",");_Signed(d,_Displacement(d,ext & 3)); }
    }
    _Out(d,")");
}

static void _EffectiveAddress(DISASSEMBLY *d,int mode,int reg,char size) {
    uint32_t base;
    switch (mode) {
        case 0: _Out(d,"D%d",reg);break;
        case 1: _Out(d,"A%d",reg);break;
        case 2: _Out(d,"(A%d)",reg);break;
        case 3: _Out(d,"(A%d)+",reg);break;
        case 4: _Out(d,"-(A%d)",reg);break;
        case 5: _Out(d,"(");_Signed(d,(int16_t)_Word(d));_Out(d,",A%d)",reg);break;
        case 6: _Indexed(d,reg);break;
        case 7:
            switch (reg) {
                case 0: _Out(d,"($%04X).W",_Word(d));break;
                case 1: base = _Word(d);_Out(d,"($%08X).L",(base << 16) | _Word(d));break;
                case 2: base = d->next;_Out(d,"($%06X,PC)",(base + (int16_t)_Word(d)) & 0xFFFFFF);break;
                case 3: _Indexed(d,-1);break;
                case 4: _Immediate(d,size);break;
            }
            break;
    }
}

//
//      MOVEM's registers, as D0-D3/A0/A6. Reversed (-(An)) has bit 0 as A7.
//
static void _RegisterList(DISASSEMBLY *d,bool reversed) {
    uint16_t mask = d->mask;
    if (reversed) {
        uint16_t r = 0;
        for (int i = 0;i < 16;i++) if (mask & (1 << i)) r |= 0x8000 >> i;
        mask = r;
    }
    bool first = true;
    for (int i = 0;i < 16;i++) {
        if (!(mask & (1 << i))) continue;
        int end = i;                                                                // A run, not across D7/A0
        while (end < 15 && end != 7 && (mask & (1 << (end + 1)))) end++;
        _Out(d,"%s%c%d",first ? "" : "/",(i < 8) ? 'D' : 'A',i & 7);
        if (end != i) _Out(d,"-%c%d",(end < 8) ? 'D' : 'A',end & 7);
        first = false;
        i = end;
    }
    if (first) _Out(d,"#0");                                                        // (None.)
}

//
//      What is in the 68020's second word (d->mask) : registers, a control register, or a bit field.
//
static void _FromSecond(DISASSEMBLY *d,char kind) {
    static const struct { int number;const char *name; } controls[] = {
        { 0,"SFC" },{ 1,"DFC" },{ 2,"CACR" },{ 0x800,"USP" },{ 0x801,"VBR" },{ 0x802,"CAAR" },{ 0x803,"MSP" },{ 0x804,"ISP" } };
    const int e = d->mask;
    switch (kind) {
        case 'R':   _Out(d,"%c%d",(e & 0x8000) ? 'A' : 'D',(e >> 12) & 7);break;
        case 'q':   _Out(d,"D%d",(e >> 12) & 7);break;
        case 'h':   _Out(d,"D%d",e & 7);break;
        case 'u':   _Out(d,"D%d",(e >> 6) & 7);break;
        case 'c':
            for (int i = 0;i < 8;i++) if (controls[i].number == (e & 0xFFF)) { _Out(d,"%s",controls[i].name);return; }
            _Out(d,"$%03X",e & 0xFFF);
            break;
        case 'f':
            if (e & 0x800) _Out(d,"{D%d:",(e >> 6) & 7); else _Out(d,"{%d:",(e >> 6) & 31);
            if (e & 0x20) _Out(d,"D%d}",e & 7); else _Out(d,"%d}",((e & 31) == 0) ? 32 : e & 31);
            break;
    }
}

//
//      Instructions whose second word says which they are.
//
static const char *_Format(DISASSEMBLY *d,const char *format) {
    const uint16_t e = d->read16(d->next & 0xFFFFFF);
    if (strncmp(format,"mul.l",5) == 0) {
        if (e & 0x400) return (e & 0x800) ? "muls.l %Km%El,%rh:%rq" : "mulu.l %Km%El,%rh:%rq";
        return (e & 0x800) ? "muls.l %Km%El,%rq" : "mulu.l %Km%El,%rq";
    }
    if (strncmp(format,"div.l",5) == 0) {
        if (e & 0x400) return (e & 0x800) ? "divs.l %Km%El,%rh:%rq" : "divu.l %Km%El,%rh:%rq";
        if ((e & 7) == ((e >> 12) & 7)) return (e & 0x800) ? "divs.l %Km%El,%rq" : "divu.l %Km%El,%rq";
        return (e & 0x800) ? "divsl.l %Km%El,%rh:%rq" : "divul.l %Km%El,%rh:%rq";
    }
    if (strncmp(format,"chk2",4) == 0 && !(e & 0x800)) {
        return (format[5] == 'b') ? "cmp2.b %Km%Eb,%rR" : (format[5] == 'w') ? "cmp2.w %Km%Ew,%rR" : "cmp2.l %Km%El,%rR";
    }
    if (strncmp(format,"moves",5) == 0 && !(e & 0x800)) {
        return (format[6] == 'b') ? "moves.b %Km%Eb,%rR" : (format[6] == 'w') ? "moves.w %Km%Ew,%rR" : "moves.l %Km%El,%rR";
    }
    return format;
}

/**
 * @brief      Disassemble one instruction. Mnemonics are in lower case, registers in upper
 *             case. Branches and PC relative addresses are shown as the address they go to.
 *             An illegal opcode is shown as dc.w.
 *
 * @param[in]  address  Where it is
 * @param[in]  read16   Reads a word of memory (with no side effects)
 * @param      buffer   The text (at least 96 characters)
 *
 * @return     The instruction's length, in bytes.
 */
int CPUDisassemble(uint32_t address,uint16_t (*read16)(uint32_t),char *buffer) {
    CPUInitialiseDecoder();
    DISASSEMBLY d = { .start = address,.next = address,.read16 = read16,.out = buffer };
    d.op = _Word(&d);
    uint16_t handler = cpuDecode[d.op];
    if (handler == 0) {
        sprintf(buffer,"dc.w $%04X",d.op);
        return 2;
    }
    int y = d.op & 7,x = (d.op >> 9) & 7;
    for (const char *f = _Format(&d,cpuFormats[cpuHandlerFormats[handler]]);*f != '\0';f++) {
        if (*f != '%') { *d.out++ = *f;continue; }
        char kind = f[1],p = f[2];
        f += 2;
        switch (kind) {
            case 'D':   _Out(&d,"D%d",(p == 'y') ? y : x);break;
            case 'A':   _Out(&d,"A%d",(p == 'y') ? y : x);break;
            case '-':   _Out(&d,"-(A%d)",(p == 'y') ? y : x);break;
            case '+':   _Out(&d,"(A%d)+",(p == 'y') ? y : x);break;
            case 'P':   _EffectiveAddress(&d,5,y,'w');break;
            case 'E':   _EffectiveAddress(&d,(d.op >> 3) & 7,y,p);break;
            case 'F':   _EffectiveAddress(&d,(d.op >> 6) & 7,x,p);break;
            case 'I':   _Immediate(&d,p);break;
            case 'q':   _Out(&d,"#%d",(p == '3') ? y : (x == 0) ? 8 : x);break;
            case 'r':   _FromSecond(&d,p);break;
            case 'Q':   _Out(&d,"#$%02X",d.op & 0xFF);break;
            case 'J':
                if (p == 'b') {
                    _Out(&d,"$%06X",(d.next + (int8_t)d.op) & 0xFFFFFF);
                } else {
                    const uint32_t base = d.next;
                    _Out(&d,"$%06X",(base + _Displacement(&d,(p == 'l') ? 3 : 2)) & 0xFFFFFF);
                }
                break;
            case 'T':   _Out(&d,"#%d",d.op & 15);break;
            case 'K':   d.mask = _Word(&d);break;
            case 'L':   _RegisterList(&d,p == 'r');break;
        }
    }
    *d.out = '\0';
    return d.next - d.start;
}
