// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the Amiga from the PC, over the serial link.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the Amiga's frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK AMIGACONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames left to run> <frame count>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      ZERO <file> <offset> <n>    Write zeros, as WRITE
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      REGS                        OK then D0-D7, A0-A7, PC and SR
//      SETREG <reg> <value>        One of them
//      PEEK <address> <n>          OK <data> : up to 4096 bytes of memory (not chips, which are 0)
//      POKE <address> <data>       As the CPU would, so chips too
//      IO <reg> [<data>]           OK <data> : a custom register, by its last 3 digits, read (which can change it), or written
//      CHIPS                       OK then the beam's line, DMACON, INTENA, INTREQ, BPLCON0, FMODE, DIWSTRT, DIWSTOP, DDFSTRT,
//                                  DDFSTOP, both copper lists, where the copper is, and the 8 bitplane pointers
//      SPRITES                     OK then each sprite's pointer
//      RESET [1]                   As the three keys do, or 1 for as if it had been switched off
//      TURBO [<n>]                 OK <n> : the CPU's speed, 1 to 8 times
//      BUILD [<ntsc> [<fast> [<chip>]]]  OK and the three : 0 or 1, megabytes, and K for an A500. From the next cold reset
//      MACHINE [<n>]               OK <n> : 1200, 500, or 32 for a CD32 (in hex as well). It changes in the next frame, if its ROM is there
//      TYPE <text>                 Type it, as if on its keyboard
//      DISK <drive> [<name>]       OK <name> : what is in a drive, 0 to 3, or put one in, or - for none
//      CD [<name>]                 The same for the CD
//      DRIVE <drive> [<name>]      The same for a hard drive, 0 or 1. It is seen at the next reset
//      PAUSE, RESUME               Stop and start it
//      RUN <frames>                Run that many frames, then pause
//      SPEED [n]                   OK <n> : times real speed, 0 flat out
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      NETWORK [<in>]              OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
//                                  4 ready. <in> 0 pretends that the cable is out, 1 in
//      REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
//                                  (a pad), U (unplugged) or M (mouse). id is its VID and PID
//      STATS                       OK <us> <cycles> <us busy> <frames> <drawn> <free memory>
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "control_module.h"
#include "hid_module.h"
#include "hid_module_local.h"
#include "folder_module.h"
#include "akiko_module.h"
#include "amiga_module.h"
#include "alice_module.h"
#include "paula_module.h"
#include "floppy_module.h"
#include "gayle_module.h"
#include "network_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_REPORT      (512)                                                       // and a USB report
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char *command = NULL;                                                        // The line coming in
static int commandLength = 0;
static char *reply;                                                                 // The line going out
static uint8_t *data;                                                               // (These are malloced : in PSRAM on the board.)
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[5];
static int argumentCount;

static bool waiting = false;                                                        // For the ROMs : there is no machine
#include "control_shared.h"

// *******************************************************************************************
//
//                                      The Amiga
//
// *******************************************************************************************

static void _Registers(void) {
    _Reply("OK");
    for (int i = 0;i < 16;i++) _AddText(" %08X",cpu.r[i]);
    _AddText(" %08X",CPUGetPC());_AddText(" %04X",CPUGetSR());
}

static void _SetRegister(void) {
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    const char kind = toupper(arguments[1][0]),n = toupper(arguments[1][1]);
    _Reply("OK");
    if ((kind == 'D' || kind == 'A') && n >= '0' && n <= '7') cpu.r[(kind == 'A' ? 8 : 0) + n - '0'] = value;
    else if (kind == 'P' && n == 'C') CPUSetPC(value);
    else if (kind == 'S' && n == 'R') CPUSetSR(value);
    else _Error("register",0);
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = CPUPeek16((address + i) & ~1) >> (((address + i) & 1) ? 0 : 8);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;) {                                                    // (Words if it can, for the chips)
        if (((address + i) & 1) == 0 && count - i >= 2) { CPUWrite(address + i,(data[i] << 8) | data[i + 1],2);i += 2; }
        else { CPUWrite(address + i,data[i],1);i++; }
    }
    _Reply("OK");
}

static void _IO(void) {
    uint32_t reg,value;
    if (!_Number(1,&reg)) { _Error("arguments",0);return; }
    if (argumentCount > 2) {
        if (!_Number(2,&value)) { _Error("arguments",0);return; }
        ALCWrite(reg & 0x1FE,value,0);_Reply("OK");
    } else { _Reply("OK");_AddText(" %04X",ALCRead(reg & 0x1FE)); }
}

static void _Disassemble(void) {                                                    // One : where the next is, and it with _ for space
    uint32_t address;
    char text[128];
    if (!_Number(1,&address)) { _Error("arguments",0);return; }
    const int length = CPUDisassemble(address,CPUPeek16,text);
    _Reply("OK");_AddText(" %06X ",address + length);
    for (const char *p = text;*p != '\0';p++) _AddText("%c",(*p == ' ') ? '_' : *p);
}

static void _Chips(void) {
    const uint16_t words[] = { alice.line,alice.dmacon,paula.intena,paula.intreq,alice.bplcon0,alice.fmode,alice.diwStart,alice.diwStop,alice.ddfStart,alice.ddfStop };
    _Reply("OK");
    for (int i = 0;i < 10;i++) _AddText(" %04X",words[i]);
    _AddText(" %06X",alice.copperList[0]);_AddText(" %06X",alice.copperList[1]);_AddText(" %06X",alice.copperPC);
    for (int i = 0;i < 8;i++) _AddText(" %06X",alice.planePointer[i]);
}

static void _SpritePointers(void) {
    _Reply("OK");
    for (int i = 0;i < 8;i++) _AddText(" %06X",alice.spritePointer[i]);
}

static void _Machine(void) {
    uint32_t n;
    if (_Number(1,&n)) AMISetModel(n);
    _Reply("OK");_AddText(" %X",AMIGetModel());
}

/**
 * @brief      BUILD [ntsc [fast [chip [directory]]]] : PAL or NTSC, megabytes of fast RAM, K of an A500's chip RAM, and the directory drive. From the next cold reset.
 */
static void _Build(void) {
    uint32_t n;
    if (_Number(1,&n)) AMISetNTSC(n != 0);
    if (_Number(2,&n)) AMISetFast(n << 20);
    if (_Number(3,&n)) AMISetChip(n);
    if (_Number(4,&n)) FOLSetWanted(n != 0);
    _Reply("OK");_AddText(" %X",AMIGetNTSC());_AddText(" %X",AMIGetFast() >> 20);_AddText(" %X",AMIGetChip());_AddText(" %X",FOLIsWanted());
}

static void _Turbo(void) {
    uint32_t n;
    if (_Number(1,&n)) AMISetTurbo(n);
    _Reply("OK");_AddText(" %X",AMIGetTurbo());
}

/**
 * @brief      MOUSE dx dy buttons : as if it had moved. dx and dy are 16 bits, signed.
 */
static void _Mouse(void) {
    uint32_t x = 0,y = 0,b = 0;
    if (!_Number(1,&x) || !_Number(2,&y)) { _Error("arguments",0);return; }
    _Number(3,&b);
    uint8_t report[9] = { x,x >> 8,y,y >> 8,0,0,b & 1,(b >> 1) & 1,(b >> 2) & 1 };
    USBREPORT r = { .type = 'M',.data = report,.length = sizeof(report) };
    HIDProcessMouseReport(&r);
    _Reply("OK");
}

/**
 * @brief      JOYSTICK port bits : hold a joystick, 1 or 2. 1 up, 2 down, 4 left, 8 right, 10 fire, 20 the second ; 0 lets go.
 */
static void _Joystick(void) {
    uint32_t port,bits;
    if (!_Number(1,&port) || !_Number(2,&bits) || port < 1 || port > 2 || bits > 0xFFF) { _Error("arguments",0);return; }
    CTRSetJoystick(port - 1,bits);
    _Reply("OK");
}

static void _Type(void) {
    int count = _Bytes(1,data,MAX_DATA - 1);
    if (count < 0) { _Error("arguments",0);return; }
    data[count] = '\0';
    KEYType((char *)data);
    _Reply("OK");
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > AMI_MAX_SPEED) { _Error("arguments",0);return; }
        AMISetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",AMIGetSpeed());
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    AMIRunFrames(frames);
    AMIDrawNextFrame();                                                             // (So a picture is of now.)
    _Reply("OK");
}

static void _Reset(void) {
    uint32_t cold = 0;
    _Number(1,&cold);
    AMIReset(cold != 0);
    _Reply("OK");
}

static void _Disk(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t drive;
    if (!_Number(1,&drive) || drive >= FLP_DRIVES) { _Error("drive",0);return; }
    if (argumentCount > 2 && (!_Name(2,name) || !FLPInsert(drive,(strcmp(name,"-") == 0) ? "" : name))) { _Error("open",0);return; }
    _Reply("OK ");
    _AddHex((const uint8_t *)FLPWhere(drive),strlen(FLPWhere(drive)));
}

static void _Drive(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t drive;
    if (!_Number(1,&drive) || drive >= HDF_DRIVES) { _Error("drive",0);return; }
    if (argumentCount > 2 && (!_Name(2,name) || !HDFInsert(drive,(strcmp(name,"-") == 0) ? NULL : name))) { _Error("open",0);return; }
    _Reply("OK ");
    _AddHex((const uint8_t *)HDFWhere(drive),strlen(HDFWhere(drive)));
}

static void _CD(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount > 1 && (!_Name(1,name) || !CDInsert((strcmp(name,"-") == 0) ? NULL : name))) { _Error("open",0);return; }
    _Reply("OK ");
    _AddHex((const uint8_t *)CDWhere(),strlen(CDWhere()));
}

static void _Statistics(void) {
    const AMISTATISTICS *s = AMIGetStatistics();
    snprintf(reply,LINE_SIZE,"OK %llX %llX %llX %X %X %X",(unsigned long long)COMClockMicroseconds(),
             (unsigned long long)cpu.totalCycles,(unsigned long long)s->busy,(unsigned)s->frames,(unsigned)s->drawn,
             (unsigned)COMGetFreeSystemMemory());
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < (int)(sizeof(arguments) / sizeof(arguments[0]))) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK AMIGACONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");         // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it is waiting for its ROMs",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",AMIIsPaused());_AddText(" %X",AMIFramesLeft());_AddText(" %X",AMIGetStatistics()->frames); }
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"CHIPS") == 0) _Chips();
    else if (strcmp(word,"DIS") == 0) _Disassemble();
    else if (strcmp(word,"SPRITES") == 0) _SpritePointers();
    else if (strcmp(word,"IO") == 0) _IO();
    else if (strcmp(word,"TURBO") == 0) _Turbo();
    else if (strcmp(word,"MACHINE") == 0) _Machine();
    else if (strcmp(word,"BUILD") == 0) _Build();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"MOUSE") == 0) _Mouse();
    else if (strcmp(word,"JOYSTICK") == 0) _Joystick();
    else if (strcmp(word,"RESET") == 0) _Reset();
    else if (strcmp(word,"DISK") == 0) _Disk();
    else if (strcmp(word,"DRIVE") == 0) _Drive();
    else if (strcmp(word,"CD") == 0) _CD();
    else if (strcmp(word,"PAUSE") == 0) { AMIPause(true);AMIDrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { AMIPause(false);_Reply("OK"); }
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (_SharedCommand(word)) { }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    if (command == NULL) {
        char *lines = malloc(LINE_SIZE * 2 + MAX_DATA);
        if (lines == NULL) return;
        command = lines;reply = lines + LINE_SIZE;data = (uint8_t *)(lines + LINE_SIZE * 2);
    }
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
