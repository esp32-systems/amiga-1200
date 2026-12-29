// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      single.c
//      Purpose :   Our 68020 against the SingleStepTests of a 68000, for what is the same on both.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      single [68000] <tests.txt> ...          As the QL project's convert.py makes them
//
//      With 68000 it is that processor. Then the frames and cycles are compared, and an address error's, but for a jump's PC.
//
//      Not compared : tests that end in an address error (a 68020 has none for data) ; the frame of any other exception
//      (it is longer) ; MOVE from SR in user mode (privileged now) ; MOVEM -(An) with An in its list ; the cycles.
//

#include <stdarg.h>
#include "cpu_module.h"
#include "cpu_module_local.h"

#define MAXRAM  (256)
typedef struct { uint32_t reg[19],prefetch[2];int ram;uint32_t address[MAXRAM],value[MAXRAM]; } STATE; // d0-7 a0-6 usp ssp sr pc

static uint8_t *memory;
static uint32_t writes[1024];
static int writeCount;
void COMPrint(char *format,...) { }
static uint32_t _R(uint32_t a,int size) { return 0; }
static void _W(uint32_t a,uint32_t d,int size) {
    for (int i = 0;i < size;i++) {
        const uint32_t at = (a + i) & 0xFFFFFF;
        memory[at ^ 1] = d >> ((size - 1 - i) * 8);
        if (writeCount < 1024) writes[writeCount++] = at;
    }
}
static const CPUMACHINE machine = { _R,_W,NULL,NULL };

static bool _ReadState(char *line,STATE *s) {
    char *p = line + 2;
    for (int i = 0;i < 19;i++) s->reg[i] = strtoul(p,&p,10);
    s->prefetch[0] = strtoul(p,&p,10);s->prefetch[1] = strtoul(p,&p,10);
    s->ram = strtoul(p,&p,10);
    if (s->ram > MAXRAM) return false;
    for (int i = 0;i < s->ram;i++) { s->address[i] = strtoul(p,&p,10);s->value[i] = strtoul(p,&p,10); }
    return true;
}

/**
 * @brief      Does an index word have a scale, or bit 8 ? A 68000 ignores those. The name has the operands, so where it is.
 */
static bool _IsNewIndex(const char *name,uint32_t pc) {
    const char *p = strchr(name,'[');
    if (p == NULL) return false;
    const bool isLong = strstr(name,".l ") != NULL;
    int at = (strstr(name,"[MOVEM") != NULL && strstr(name,", #]") != NULL) ? 2 : 1; // (The list is first, if named last.)
    for (;*p != '\0' && *p != ']';p++) {
        if (*p == '#') at += isLong && strncmp(name + 6,"MOVEM",5) != 0 ? 2 : 1;
        if (strncmp(p,"(d16",4) == 0 || strncmp(p,"(xxx).w",7) == 0) at++;
        if (strncmp(p,"(xxx).l",7) == 0) at += 2;
        if (strncmp(p,"Xn)",3) == 0) { if (*(uint16_t *)(memory + ((pc + at * 2) & 0xFFFFFE)) & 0x700) return true;at++; }
    }
    return false;
}

int main(int argc,char *argv[]) {
    static char line[65536],name[256];
    static STATE b,a;
    memory = calloc(1,0x1000000);
    if (memory == NULL || !CPUInitialise(&machine,memory,0x200000)) return 2;
    CPUShowChip(false);
    CPUSetPages(0,256,memory,NULL);                                                 // Writes all come to us
    const bool is68000 = argc > 1 && strcmp(argv[1],"68000") == 0;
    CPUSetModel(is68000,0x200000);
    if (is68000) CPUShowChip(false);
    for (int f = is68000 ? 2 : 1;f < argc;f++) {
        FILE *in = fopen(argv[f],"r");
        if (in == NULL) return 2;
        int slow = 0,ourTime = 0,theirTime = 0;
        char slowName[64] = "";
        int tests = 0,failures = 0,exceptions = 0,skipped = 0,shown = 0;
        while (fgets(line,sizeof(line),in) != NULL) {
            if (line[0] != 'T') continue;
            bool isError = line[2] == 'A';
            snprintf(name,sizeof(name),"%.200s",line + 4);
            if (fgets(line,sizeof(line),in) == NULL || !_ReadState(line,&b) || fgets(line,sizeof(line),in) == NULL || !_ReadState(line,&a) || fgets(line,sizeof(line),in) == NULL) break;
            const int length = atoi(line + 2);
            if (is68000) isError = isError && a.reg[18] != b.reg[18] && (a.reg[17] & 0x2000) && a.reg[16] <= b.reg[16] - 14 + 8 && a.reg[16] != b.reg[16];
            const uint16_t op = b.prefetch[0];
            tests++;
            if (!is68000 && (isError || ((op & 0xFFC0) == 0x40C0 && !(b.reg[17] & 0x2000)) || ((op & 0xFFB8) == 0x48A0 && (b.prefetch[1] & (0x80 >> (op & 7)))))) { skipped++;continue; }
            for (int i = 0;i < b.ram;i++) memory[b.address[i] ^ 1] = b.value[i];
            for (int i = 0;i < 2;i++) *(uint16_t *)(memory + ((b.reg[18] + i * 2) & 0xFFFFFE)) = b.prefetch[i];
            static const char *bad[] = { "e502 [ASL.b Q, D2] 1583","e502 [ASL.b Q, D2] 1761","80ef [DIVU (d16, A7), D0] 5745" };
            bool isBad = false;                                                     // Wrong in the suite : the QL project found them
            for (int i = 0;i < 3;i++) isBad |= strncmp(name,bad[i],strlen(bad[i])) == 0;
            if (isBad || (!is68000 && (op == 0x4E73 || ((op & 0xF0FF) == 0x60FF)))) { skipped++;continue; } // RTE's frame, and Bcc.L
            if (!is68000 && _IsNewIndex(name,b.reg[18])) { skipped++;continue; }
            CPUSetSR(0x2700);
            cpu.usp = b.reg[15];cpu.isp = cpu.r[15] = b.reg[16];cpu.vbr = 0;
            CPUSetSR(b.reg[17]);
            for (int i = 0;i < 15;i++) cpu.r[i] = b.reg[i];
            cpu.irqLevel = 0;cpu.stopped = cpu.halted = cpu.nmiTaken = false;
            CPUSetPC(b.reg[18]);
            writeCount = 0;
            const int cycles = CPUExecute(1) / 2;
            if (isError) {
                const uint32_t vector = (*(uint16_t *)(memory + 12) << 16 | *(uint16_t *)(memory + 14)) & 0xFFFFFE,sp = a.reg[16];
                const char *what = "";
                exceptions++;
                if ((CPUGetPC() & CPU_ADDRESS) != vector) what = "no address error";
                else if (cpu.r[15] != sp) what = "SSP";
                else {
                    for (int i = 0;i < 15 && what[0] == '\0';i++) if (cpu.r[i] != a.reg[i]) { static char t[80];snprintf(t,sizeof(t),"%c%d is %X not %X, was %X",(i < 8) ? 68 : 65,i & 7,(unsigned)cpu.r[i],(unsigned)a.reg[i],(unsigned)b.reg[i]);what = t; }
                    //
                    //      A jump's frame isn't as they have it, but as FS-UAE has (_AddressError()). Bit 3 of the status is clear, and the
                    //      PC is after the opcode, or for BSR is where it was going.
                    //
                    const bool isJump = memory[(sp + 1) ^ 1] & 2;
                    const uint32_t jumpPC = ((op & 0xFF00) == 0x6100) ? (memory[(sp + 2) ^ 1] << 24 | memory[(sp + 3) ^ 1] << 16 | memory[(sp + 4) ^ 1] << 8 | memory[(sp + 5) ^ 1]) : b.reg[18] + 2;
                    for (int i = 0;i < a.ram && isJump;i++) {
                        const uint32_t at = a.address[i] - sp;
                        if (at == 1) a.value[i] &= ~8;
                        if (at >= 10 && at < 14) a.value[i] = (jumpPC >> ((13 - at) * 8)) & 0xFF;
                    }
                    for (int i = 0;i < a.ram && what[0] == '\0';i++) {
                        const uint32_t at = a.address[i] - sp;
                        static const char *parts[] = { "status","address","address","IR","SR","PC","PC" };
                        if (at < 14 && memory[a.address[i] ^ 1] != a.value[i]) { static char t[80];snprintf(t,sizeof(t),"%s at %d is %02X not %02X",parts[at / 2],(int)at,memory[a.address[i] ^ 1],(unsigned)a.value[i]);what = t; }
                    }
                }
                if (what[0] != '\0') { failures++;if (shown++ < 3) printf("Fault : %s : %.40s\n",what,name); }
                continue;
            }
            if (is68000 && cycles != length && (op & 0xF0C0) != 0x80C0) { slow++;ourTime = cycles;theirTime = length;snprintf(slowName,sizeof(slowName),"%.50s",name); }
            uint32_t now[19];
            for (int i = 0;i < 15;i++) now[i] = cpu.r[i];
            now[17] = CPUGetSR();now[18] = CPUGetPC() & CPU_ADDRESS;
            now[15] = (now[17] & 0x2000) ? cpu.usp : cpu.r[15];now[16] = (now[17] & 0x2000) ? cpu.r[15] : cpu.isp;
            if (!is68000 && (now[17] & 0x5000)) { skipped++;continue; }                           // M or T0 : a 68000 has neither
            const bool isException = !is68000 && (a.reg[16] == b.reg[16] - 6 || ((op & 0xF1C0) == 0x4180 && now[18] == ((*(uint16_t *)(memory + 24) << 16 | *(uint16_t *)(memory + 26)) & 0xFFFFFF))) && (a.reg[17] & 0x2000);
            uint32_t ignore = 0;
            if ((op & 0xF138) == 0xE020 && (op & 0xC0) != 0xC0 && (int)(b.reg[(op >> 9) & 7] & 63) > (8 << ((op >> 6) & 3))) ignore = 0x11; // ASR by a lot
            if ((op & 0xF0C0) == 0x80C0) ignore |= (a.reg[17] & 2) ? 0x0D : 0;      // DIV that overflows
            if ((op & 0xF140) == 0x4100 && (op & 0x1C0) != 0x1C0) ignore |= 0x0F;   // CHK
            char why[512] = "";
            for (int i = 0;i < 19;i++) {
                uint32_t is = now[i],want = a.reg[i];
                if (i == 17) { is &= ~ignore;want &= ~ignore; }
                if (i == 18) want &= 0xFFFFFF;
                if (isException && i == 16) want = is;                              // (The frame's size)
                if (is != want && strlen(why) < 400) sprintf(why + strlen(why)," %d is %X not %X",i,(unsigned)is,(unsigned)want);
            }
            if (isException) exceptions++;
            else {
                for (int i = 0;i < a.ram;i++) if (memory[a.address[i] ^ 1] != a.value[i] && strlen(why) < 400)
                    sprintf(why + strlen(why)," %X holds %X not %X",(unsigned)a.address[i],memory[a.address[i] ^ 1],(unsigned)a.value[i]);
                for (int i = 0;i < writeCount && strlen(why) < 400;i++) {
                    bool isListed = false;
                    for (int j = 0;j < a.ram;j++) isListed |= a.address[j] == writes[i];
                    if (!isListed) sprintf(why + strlen(why)," %X was written",(unsigned)writes[i]);
                }
            }
            if (why[0] != '\0') { failures++;if (shown++ < 3) printf("%.40s SR %X :%s\n",name,(unsigned)b.reg[17],why); }
        }
        fclose(in);
        if (slow != 0) printf("Time %d of %d, as %s : %d not %d\n",slow,tests,slowName,ourTime,theirTime);
        printf("tests %d failures %d exceptions %d skipped %d %s\n",tests,failures,exceptions,skipped,strrchr(argv[f],'/') + 1);
    }
    return 0;
}
