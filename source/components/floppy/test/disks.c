// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disks.c
//      Purpose :   The floppy drives and archives, for disks.py.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      disks read in.adf out.mfm speed             Each track by Paula's DMA, with the sync word : 6400 words of each
//      disks write in.adf in.mfm out.adf           Write tracks of 6400 words to it, and what that leaves
//      disks signals in.adf                        Checks of the signals. Says what is wrong
//      disks unpack file                           As FLPInsert() would, each disk in it, to file.1 and so on
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "floppy_module.h"
#include "alice_module.h"
#include "paula_module.h"
#include "cia_module.h"
#include "storage_module.h"

#define WORDS               (6400)
#define BUFFER              (0x20000)

ALICE alice;AMIMACHINE amiga;PAULA paula;CIA cia1,cia2;

static int64_t now = 0;
static int syncs = 0,done = 0,holes = 0,failed = 0,saves = 0;
static int64_t holeAt = 0,doneAt = 0;

void COMPrint(char *format,...) { }
int64_t AMITime(void) { return now; }
void PAUSetRequest(int n) { if (n == INT_DSKSYN) syncs++;if (n == INT_DSKBLK) { done++;doneAt = now; } }
void CIAFlag(CIA *c,int bit) { if (c == &cia2 && bit == 4) { holes++;holeAt = now; } }

bool PAUDiskWord(uint16_t d) {                                                      // As paula.c's
    if (!paula.disk.isOn || paula.disk.isWriting || !paula.disk.isSynced) return false;
    *(uint16_t *)(amiga.chip + paula.disk.pointer) = d;paula.disk.pointer += 2;
    if (((--paula.disk.length) & 0x3FFF) == 0) { paula.disk.isOn = false;PAUSetRequest(INT_DSKBLK); }
    return true;
}
uint16_t PAUDiskWriteWord(void) {
    const uint16_t d = *(uint16_t *)(amiga.chip + paula.disk.pointer);
    paula.disk.pointer += 2;
    if (((--paula.disk.length) & 0x3FFF) == 0) paula.disk.isOn = false;
    return d;
}

static FILE *files[4];                                                              // Storage, as files here
int32_t FSOpenMode(char *name,int mode) {
    if (mode & FSMODE_WRITE) saves++;
    for (int i = 0;i < 4;i++) if (files[i] == NULL) { files[i] = fopen(name[0] == '/' && !strncmp(name,"/amiga",6) ? name + 1 : name,(mode & FSMODE_CREATE) ? "wb+" : "rb");return files[i] == NULL ? -3 : i; }
    return -11;
}
int32_t FSSize(int32_t h) { struct stat s;fflush(files[h]);fstat(fileno(files[h]),&s);return s.st_size; }
int32_t FSRead(int32_t h,void *d,uint32_t n) { return fread(d,1,n,files[h]); }
int32_t FSWrite(int32_t h,void *d,uint32_t n) { return fwrite(d,1,n,files[h]); }
int32_t FSClose(int32_t h) { fclose(files[h]);files[h] = NULL;return 0; }
int32_t FSStatus(char *name,FSOBJECTINFO *o) { struct stat s;memset(o,0,sizeof(*o));if (stat(name + 1,&s) != 0) return -1;o->size = s.st_size;return 0; }
int32_t FSCreateDirectory(char *name) { return mkdir(name + 1,0755); }

static void _Line(void) { now += AMI_LINE;FLPRun(now); }
static void _Wait(int64_t clocks) { for (const int64_t to = now + clocks;now < to;) _Line(); }
static void _Check(bool isRight,const char *what) { if (!isRight) { failed++;printf("WRONG : %s\n",what); } }

static uint8_t _Lines(int n,bool motor,int side,bool in) { return 0x7F & ~((n < 0 ? 0 : 8 << n) | (side ? 4 : 0) | (in ? 2 : 0)) | (motor ? 0 : 0x80); }
static void _Choose(int n,bool motor,int side) { FLPWriteSignals(_Lines(-1,motor,side,true));FLPWriteSignals(_Lines(n,motor,side,true)); }
static void _Step(int n,int side,bool in) { const uint8_t l = _Lines(n,true,side,in);FLPWriteSignals(l & ~1);FLPWriteSignals(l | 1);_Wait(AMI_CLOCK / 300); }

static uint8_t *_Read(const char *name,uint32_t *size) {
    FILE *f = fopen(name,"rb");
    if (f == NULL) { printf("No %s\n",name);exit(1); }
    fseek(f,0,SEEK_END);*size = ftell(f);rewind(f);
    uint8_t *d = malloc(*size);
    if (fread(d,1,*size,f) != *size) exit(1);
    fclose(f);
    return d;
}

static void _DMA(bool isWriting) {
    paula.disk.pointer = BUFFER;paula.disk.length = 0x8000 | (isWriting ? 0x4000 : 0) | WORDS;
    paula.disk.isSynced = isWriting;paula.disk.isWriting = isWriting;paula.disk.isOn = true;done = 0;
    if (isWriting) FLPStartWriting();
    for (int i = 0;i < 40000 && paula.disk.isOn;i++) _Line();
    if (paula.disk.isOn) { printf("WRONG : the DMA never ended\n");exit(1); }
}

static void _Signals(void) {
    FLPReset();_Choose(1,false,0);_Check((FLPReadSignals() & 0x3C) == 0x3C,"DF1 is there, with one drive and no disk");
    FLPInsertData(2,calloc(1,901120),901120,"");FLPReset();                         // A disk in a drive means it is there
    _Choose(2,false,0);_Check(!(FLPReadSignals() & 0x20),"DF2 isn't there with a disk in");
    FLPInsertData(2,NULL,0,"");FLPSetDrives(2);FLPReset();
    _Choose(-1,false,0);_Check((FLPReadSignals() & 0x3C) == 0x3C,"no drive chosen, but signals");
    _Choose(1,false,0);_Check(!(FLPReadSignals() & 0x04),"an empty drive has no change signal");
    uint32_t id = 0;                                                                // Motor on, off, then 32 times
    _Choose(1,true,0);_Choose(1,false,0);
    for (int i = 0;i < 32;i++) { _Choose(1,false,0);id = (id << 1) | ((FLPReadSignals() & 0x20) ? 0 : 1); }
    _Check(id == 0xFFFFFFFF,"DF1's identity");
    id = 0;for (int i = 0;i < 32;i++) { _Choose(2,false,0);id = (id << 1) | ((FLPReadSignals() & 0x20) ? 0 : 1); }
    _Check(id == 0,"DF2 isn't there, but answers");
    _Choose(0,false,0);
    _Check(!(FLPReadSignals() & 0x10),"track 0");
    _Check(!(FLPReadSignals() & 0x20),"DF0 doesn't say what it is");                // (All 1s : Bobs Bad Day waits for it)
    FLPWriteSignals(0x7D);FLPWriteSignals(0xF5);_Wait(AMI_CLOCK);                   // Its motor's signal goes off just as it is
    _Check(!(FLPReadSignals() & 0x20),"DF0 isn't ready");holes = 0;_Wait(AMI_CLOCK);// chosen : it is on (and that game's reading)
    _Check(holes > 3,"the motor didn't take the signal from before");
    _Choose(0,false,0);
    _Choose(0,true,0);_Wait(AMI_CLOCK / 1000);_Check(FLPReadSignals() & 0x20,"ready at once");
    _Wait(AMI_CLOCK / 2);_Check(!(FLPReadSignals() & 0x20),"never ready");
    _Step(0,0,true);_Check(FLPCylinder(0) == 1 && (FLPReadSignals() & 0x10),"a step in");
    _Step(0,0,false);_Step(0,0,false);_Check(FLPCylinder(0) == 0 && !(FLPReadSignals() & 0x10),"steps out");
    for (int i = 0;i < 100;i++) _Step(0,0,true);
    _Check(FLPCylinder(0) == 83,"stops at the end");
    holes = 0;while (holes == 0) _Line();
    const int64_t from = holeAt;
    holes = 0;while (holes < 10) _Line();
    const double turn = (double)(holeAt - from) / 10 / AMI_CLOCK * 1000;
    printf("Once round : %.2fms\n",turn);
    _Check(turn > 198 && turn < 204,"the index hole's time");
    _Choose(0,false,0);holes = 0;_Wait(AMI_CLOCK);_Check(holes == 0,"index holes with the motor off");
}

int main(int argc,char *argv[]) {
    uint32_t size;
    amiga.chip = calloc(1,AMI_CHIP_SIZE);
    alice.dmacon = DMA_MASTER | DMA_DISK;paula.disk.sync = 0x4489;paula.adkcon = 0x0400;
    if (strcmp(argv[1],"unpack") == 0) {
        const int n = FLPCountDisks(argv[2]);
        printf("%d disks\n",n);
        for (int i = 0;i < n;i++) {
            char name[300];
            snprintf(name,sizeof(name),"%s#%d",argv[2],i + 1);
            if (!FLPInsert(0,name)) printf("WRONG : %s can't be used\n",name);
            else if (argc > 3) { snprintf(name,sizeof(name),"%s.%d",argv[3],i + 1);FILE *o = fopen(name,"wb");fwrite(FLPData(0),1,901120,o);fclose(o); }
        }
        return 0;
    }
    uint8_t *disk = _Read(argv[2],&size);
    if (!FLPInsertData(0,disk,size,"/out.adf")) return 1;
    for (int i = 0;i < 30;i++) FLPFrame();
    if (strcmp(argv[1],"signals") == 0) { _Signals();printf("%d wrong\n",failed);return failed != 0; }
    FLPReset();_Choose(0,true,0);_Wait(AMI_CLOCK / 2);
    const bool isWriting = strcmp(argv[1],"write") == 0;
    FILE *f = isWriting ? NULL : fopen(argv[3],"wb");
    uint32_t mfmSize = 0;
    uint8_t *mfm = isWriting ? _Read(argv[3],&mfmSize) : NULL;
    int64_t slowest = 0;
    FLPSetSpeed(isWriting ? 1 : atoi(argv[4]));
    for (int t = 0;t < 160;t++) {
        _Choose(0,true,t & 1);
        if (isWriting) for (int i = 0;i < WORDS * 2;i++) amiga.chip[(BUFFER + i) ^ 1] = mfm[t * WORDS * 2 + i];
        const int64_t from = now;
        _DMA(isWriting);
        if (now - from > slowest) slowest = now - from;
        if (!isWriting) for (int i = 0;i < WORDS * 2;i++) fputc(amiga.chip[(BUFFER + i) ^ 1],f);
        if (t & 1) _Step(0,1,true);
    }
    printf("Slowest track %.0fms, %d syncs\n",(double)slowest * 1000 / AMI_CLOCK,syncs);
    if (f != NULL) fclose(f);
    _Choose(0,false,0);
    if (isWriting) {                                                                // It is saved by FLPFrame()
        f = fopen(argv[4],"wb");fwrite(FLPData(0),1,size,f);fclose(f);
        saves = 0;for (int i = 0;i < 60;i++) FLPFrame();
        _Check(saves == 1,"it wasn't saved once");
        free(mfm);
    }
    return failed != 0;
}
