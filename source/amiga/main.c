// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Amiga A1200, A500 and CD32.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      In the runtime, these options can be given (help.txt has them too) :
//
//          -df0 -df1 -df2 -df3 <file>  A disk, on the storage
//          -adf0 ... -adf3 <file>      A disk, from the PC
//          -hd0 -hd1 <file>    A hard drive (HDF), on the storage
//          -rom <file>         Another Kickstart (from the PC, not the storage)
//          -machine <n>        1200 or 500
//          -directory <n>      1 : /software/amiga-1200/drive on the storage is a drive, SD0
//          -ntsc <n>           1 is an NTSC Amiga, 0 a PAL one
//          -chip <n>           Kilobytes of an A500's chip RAM : 512 or 1024
//          -fast <n>           Megabytes of fast RAM : 0, 1, 2, 4 or 8
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -turbo <n>          The CPU's speed only, 1 to 8 times
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -every <n>          and every n frames, with the frame's number after its name
//          -dump <file>        Save the chip RAM when it closes
//          -wav <file>         Save the sound
//          -debug              Start stopped, in the debugger (Scroll Lock)
//          -type <text>        Type this, once Workbench is likely to be ready. \n is RETURN
//          -do <list>          What to do, and when : <frame>:<what>, comma separated. fire, fire0 (the mouse's port), up, down,
//                              left, right, lmb, rmb for 10 frames ; key<USB code in hex> ; m<x>/<y> moves the mouse ; reset ;
//                              df<n>=<file> puts in a disk from the PC
//

#include <string.h>
#include <stdlib.h>
#include "amiga.h"
#include "amiga_module.h"
#include "alice_module.h"
#include "lisa_module.h"
#include "paula_module.h"
#include "floppy_module.h"
#include "gayle_module.h"
#include "folder_module.h"
#include "akiko_module.h"
#include "control_module.h"
#include "roms_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#include "storage_module.h"
#endif

#define FLAT_OUT_US     (14000)
#define READY_FRAMES    (1500)

//
//      What is played : Paula's, and a CD's with it.
//
static void _Sound(int16_t *stereo,int frames) { AUDFill(stereo,frames);if (bus.isCD) AKIMix(stereo,frames,SNDGetSampleFrequency()); }

static ROMFILE roms[] = { { "amiga-os-310-a1200.rom",AMI_ROM_SIZE },{ NULL } };     // Kickstart 3.1
static ROMFILE oldROMs[] = { { "amiga-os-130.rom",AMI_ROM_SIZE / 2 },{ NULL } };    // An A500's, Kickstart 1.3
static ROMFILE cdROMs[] = { { "amiga-cd32.rom",AMI_ROM_SIZE * 2 },{ NULL } }; // A CD32's two, Kickstart first
#define OTHER_ROM       STG_ROMS "amiga-1200/kick.rom"                                      // Used instead for the A1200, if it is there

static uint32_t framesWanted = 0,every = 0;
static const char *pictureFile = NULL,*dumpFile = NULL,*typeText = NULL,*soundFile = NULL;
static char *toDo = NULL,*menuKeys = NULL;

/**
 * @brief      All of a file from the PC. NULL if it can't be read.
 */
static uint8_t *_ReadFile(const char *name,uint32_t *size) {
    FILE *f = fopen(name,"rb");
    if (f == NULL) { LOG("Can't read %s",name);return NULL; }
    fseek(f,0,SEEK_END);*size = ftell(f);fseek(f,0,SEEK_SET);
    uint8_t *data = malloc(*size + 1);
    if (data != NULL && fread(data,1,*size,f) != *size) { free(data);data = NULL; }
    fclose(f);
    return data;
}

static bool _FileROM(const char *name) {                                            // One from the PC
    uint32_t size;
    uint8_t *rom = _ReadFile(name,&size);
    const bool ok = rom != NULL && AMISetROM(rom,size);
    free(rom);
    return ok;
}

static bool _OtherROM(void) {
    const int32_t h = STGIsAvailable() ? FSOpenMode(OTHER_ROM,FSMODE_READ) : -1;
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    uint8_t *rom = (size == AMI_ROM_SIZE || size == AMI_ROM_SIZE / 2) ? malloc(size) : NULL;
    const bool ok = rom != NULL && FSRead(h,rom,size) == size && AMISetROM(rom,size);
    LOG("%s %s",OTHER_ROM,ok ? "is used" : "can't be used");
    free(rom);
    FSClose(h);
    return ok;
}

static ROMFILE *_ROMFor(int model) { return (model == 500) ? oldROMs : (model == 32) ? cdROMs : roms; }

/**
 * @brief      Kickstart : -rom's, or the storage's other one, or the usual, which is waited for if it isn't there.
 *
 * @return     false if there is none, and nobody to put it there
 */
static bool _LoadROM(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        if (strcmp(COMArgument(i),"-rom") == 0 && COMArgument(i + 1) != NULL && _FileROM(COMArgument(i + 1))) return true;
    }
    if (AMIGetModel() == 1200 && _OtherROM()) return true;
    ROMFILE *rom = _ROMFor(AMIGetModel());
    CTLSetWaiting(true);
    if (!ROMLoad("amiga-1200",rom,CTLUpdate) || !AMISetROM(rom->data,rom->size)) return false;
    ROMFree(rom);
    CTLSetWaiting(false);
    return true;
}

/**
 * @brief      Be the other machine, from now, as if just turned on.
 *
 * @return     false if its ROM isn't there. Then nothing has changed
 */
bool APPChangeModel(int model) {
    ROMFILE *rom = _ROMFor(model);
    if (model != 1200 || !_OtherROM()) {
        if (!ROMTryAgain("amiga-1200",rom)) { LOG("%s isn't there",rom->name);return false; }
        const bool ok = AMISetROM(rom->data,rom->size);
        ROMFree(rom);
        if (!ok) return false;
    }
    AMISetModel(model);
    AMIReset(true);
    return true;
}

static void _InsertFile(int drive,const char *name) {                               // (Never written back : it isn't the storage's)
    uint32_t size;
    char called[256],file[256];
    snprintf(called,sizeof(called),"PC:%.240s",name);snprintf(file,sizeof(file),"%s",name);
    char *hash = strrchr(file,'#');                                                 // Which disk in a ZIP
    if (hash != NULL) *hash = '\0';
    uint8_t *data = _ReadFile(file,&size);
    if (data != NULL && !FLPInsertPacked(drive,data,size,called)) LOG("%s can't be used as a disk",name);
}

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (value == NULL) continue;
        if (strncmp(option,"-df",3) == 0 && option[3] >= '0' && option[3] < '4' && !FLPInsert(option[3] - '0',value)) LOG("%s can't be used as a disk",value);
        if ((strcmp(option,"-hd0") == 0 || strcmp(option,"-hd1") == 0) && !HDFInsert(option[3] - '0',value)) LOG("%s can't be used as a hard drive",value);
        if (strncmp(option,"-adf",4) == 0 && option[4] >= '0' && option[4] < '4') _InsertFile(option[4] - '0',value);
        if (strcmp(option,"-machine") == 0) AMISetModel(atoi(value));
        if (strcmp(option,"-cd") == 0 && !CDInsert(value)) LOG("%s can't be used as a CD",value);
        if (strcmp(option,"-directory") == 0) FOLSetWanted(atoi(value) != 0);
        if (strcmp(option,"-ntsc") == 0) AMISetNTSC(atoi(value) != 0);
        if (strcmp(option,"-chip") == 0) AMISetChip(atoi(value));
        if (strcmp(option,"-fast") == 0) AMISetFast(atoi(value) << 20);
        if (strcmp(option,"-speed") == 0) AMISetSpeed(atoi(value));
        if (strcmp(option,"-turbo") == 0) AMISetTurbo(atoi(value));
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-every") == 0) every = atoi(value);
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-wav") == 0) soundFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-menu") == 0) menuKeys = strdup(value);
        if (strcmp(option,"-do") == 0) toDo = strdup(value);
    }
}

// *******************************************************************************************
//
//                                  For tests, on the PC
//
// *******************************************************************************************

static bool _SavePicture(const char *name) {
    FILE *f = fopen(name,"wb");
    if (f == NULL) { LOG("Can't write %s",name);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int i = 0;i < BUS_CHIP_SIZE;i++) fputc(bus.chip[i ^ 1],f);
    return fclose(f) == 0;
}

static void _Type(void) {
    char *text = strdup(typeText),*to = text;
    for (const char *p = typeText;*p != '\0';p++) if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    *to = '\0';
    KEYType(text);
    free(text);typeText = NULL;
}

static void _Do(const char *what,bool isDown) {
    static const struct { const char *name;int port,joystick,button; } moves[] = {
        { "fire",1,16,0 },{ "fire0",0,16,0 },{ "second",1,32,0 },{ "yellow",1,0x80,0 },{ "green",1,0x100,0 },{ "forward",1,0x200,0 },{ "back",1,0x400,0 },{ "play",1,0x800,0 },{ "up",1,1,0 },{ "down",1,2,0 },{ "left",1,4,0 },{ "right",1,8,0 },
        { "lmb",0,0,1 },{ "rmb",0,0,2 }
    };
    for (unsigned i = 0;i < sizeof(moves) / sizeof(moves[0]);i++) if (strcmp(what,moves[i].name) == 0) {
        if (moves[i].joystick != 0) CTRSetJoystick(moves[i].port,isDown ? moves[i].joystick : 0); else CTRSetButtons(0,isDown ? moves[i].button : 0);
    }
    if (strncmp(what,"host",4) == 0) INPKey(strtol(what + 4,NULL,16),0,isDown);     // One of the emulator's
    if (strncmp(what,"key",3) == 0) KEYPressUSB(strtol(what + 3,NULL,16),isDown);
    if (!isDown) return;
    if (strcmp(what,"reset") == 0) AMIReset(false);
    if (what[0] == 'm' && strchr(what,'/') != NULL) CTRMoveMouse(atoi(what + 1),atoi(strchr(what,'/') + 1));
    if (strncmp(what,"cd=",3) == 0 && !CDInsert(what + 3)) LOG("%s can't be used as a CD",what + 3);
    if (strncmp(what,"df",2) == 0 && what[3] == '=') _InsertFile(what[2] - '0',what + 4);
}

static void _DoWhatIsDue(uint32_t frame) {
    if (toDo == NULL) return;
    char *list = strdup(toDo);
    for (char *p = strtok(list,",");p != NULL;p = strtok(NULL,",")) {
        char *what = strchr(p,':');
        if (what == NULL) continue;
        *what++ = '\0';
        const uint32_t at = atoi(p);
        if (frame == at || frame == at + 10) _Do(what,frame == at);
    }
    free(list);
}

static void _SaveSound(bool isEnd) {                                                // Instead of playing it
    static FILE *f = NULL;
    static uint32_t bytes = 0,carry = 0;
    if (f == NULL) {
        f = fopen(soundFile,"wb");
        if (f == NULL) { LOG("Can't write %s",soundFile);soundFile = NULL;return; }
        fseek(f,44,SEEK_SET);
    }
    static int16_t samples[2048];
    carry += 48000 * (alice.lines) * BUS_LINE / 1000;
    const int count = carry / (BUS_CLOCK / 1000);
    carry %= BUS_CLOCK / 1000;
    _Sound(samples,count);
    bytes += fwrite(samples,1,count * 4,f);
    if (!isEnd) return;
    const uint32_t header[11] = { 0x46464952,bytes + 36,0x45564157,0x20746D66,16,0x00020001,48000,192000,0x00100004,0x61746164,bytes };
    fseek(f,0,SEEK_SET);
    fwrite(header,4,11,f);
    fclose(f);f = NULL;
}

// *******************************************************************************************

#ifdef CPU_DEBUGGER
static void _DebuggerReset(void) { AMIReset(false); }
#endif

int MAINPROGRAM(void) {
    STGInitialise();SETReadDisplay();                                               // (It says what the display is.)
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    if (!AMIInitialise()) { LOG("Not enough memory");return 1; }                    // (Before it waits, and others take it)
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (!_LoadROM()) return 1;                                                      // (They say which machine.)
    AUDSetRate(SNDGetSampleFrequency());
    if (soundFile == NULL) SNDSetSource(_Sound);
    INPInitialise();
    #ifdef CPU_DEBUGGER
    DBGSetMachine(CTLUpdate,_DebuggerReset);
    #endif
    AMIReset(true);
    #ifndef RUNTIME
    LOG("Internal memory : %d free, %d of it for DMA",(int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    #endif
    LOG("Amiga started");
    AMISTATISTICS *s = AMIGetStatistics(),last = *s;
    int menuWaits = 0;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        const int model = bus.isOld ? 500 : bus.isCD ? 32 : 1200;
        if (AMIGetModel() != model && !APPChangeModel(AMIGetModel())) AMISetModel(model); // (control.py's MACHINE)
        if (MENUpdate()) {
            if (menuKeys != NULL && *menuKeys != '\0') {                            // (A test : a key at a time,
                INPKey(strtol(menuKeys,&menuKeys,16),0,true);
                if (*menuKeys == ',') menuKeys++;
            } else if (framesWanted != 0 && ++menuWaits > 3) break;                 // then it is left open for a picture)
            COMUpdate();continue;
        }
        menuWaits = 0;
        INPUpdate();
        while (AMIUpdate()) {
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (typeText != NULL && s->frames >= READY_FRAMES) _Type();
            _DoWhatIsDue(s->frames);
            if (soundFile != NULL) _SaveSound(enough);
            if (every != 0 && pictureFile != NULL && (s->frames + 1) % every == 0) AMIDrawNextFrame();
            if (every != 0 && pictureFile != NULL && s->frames % every == 0) {
                char name[256];
                snprintf(name,sizeof(name),"%s-%05d.ppm",pictureFile,(int)s->frames);
                _SavePicture(name);
            }
            if (s->frames % 500 == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of 500 drawn, %dus out of step",(int)((s->busy - last.busy) / (500 * 200)),(int)(s->drawn - last.drawn),s->outOfStep);
                last = *s;
            }
            if (framesWanted != 0 && s->frames + 4 >= framesWanted) AMIDrawNextFrame(); // (Both fields)
            if (enough || AMIGetSpeed() != 0 || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    if (pictureFile != NULL && every == 0 && !_SavePicture(pictureFile)) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
