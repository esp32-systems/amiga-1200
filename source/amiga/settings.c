// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   The settings, and keeping them in a file on the storage.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is amiga.cfg : a line for each, its name and value. A line that isn't known, or a value that
//      can't be, is ignored. It is written when the menu closes, if something was changed. The command
//      line's options are used after it is read. (From the C128's.)
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "input.h"
#include "amiga_module.h"
#include "floppy_module.h"
#include "gayle_module.h"
#include "folder_module.h"
#include "akiko_module.h"
#include "paula_module.h"
#include "sound_module.h"
#include "display_module.h"
#include "storage_module.h"

#define FILE_NAME       "/software/amiga-1200/amiga.cfg"
#define FILE_SIZE       (2048)                                                      // The most that is read
#define USUAL_VOLUME    (70)

static int volume = USUAL_VOLUME;

int SETGetVolume(void) { return volume; }
void SETSetVolume(int percent) { volume = percent;SNDSetVolume(percent); }

static int _GetNTSC(void) { return AMIGetNTSC(); }
static void _SetNTSC(int n) { AMISetNTSC(n != 0); }
static int _GetFolder(void) { return FOLIsWanted(); }
static void _SetFolder(int n) { FOLSetWanted(n != 0); }
static int _GetFast(void) { return AMIGetFast() >> 20; }
static void _SetFast(int n) { if (n == 0 || n == 1 || n == 2 || n == 4 || n == 8) AMISetFast(n << 20); }

//
//      The board's display, 50Hz or 60Hz. It is needed before the rest, and a monitor may not show 50Hz. So that is
//      tried : the file says 60 again as soon as it has started, until someone who can see it says to keep it.
//
static int display = 60;
static bool trying = false,tryNext = false;

int SETGetDisplay(void) { return display; }
void SETSetDisplay(int hertz) { display = hertz; }
bool SETIsTrying(void) { return trying; }
void SETKeepDisplay(void) { trying = false;display = DSPGetRefresh(); }
bool SETTryDisplay(void) {                                                          // From the next start
    display = 110 - DSPGetRefresh();tryNext = display == 50;
    const bool ok = SETSave();
    tryNext = false;
    return ok;
}

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "machine",32,1200,AMIGetModel,AMISetModel },                                  // 32 is a CD32
    { "chip",512,1024,AMIGetChip,AMISetChip },                                      // An A500's, in K
    { "ntsc",0,1,_GetNTSC,_SetNTSC },
    { "fast",0,8,_GetFast,_SetFast },                                               // Megabytes
    { "directory",0,1,_GetFolder,_SetFolder },                                      // /software/amiga-1200/drive is a drive
    { "turbo",1,8,AMIGetTurbo,AMISetTurbo },
    { "drives",1,4,FLPGetDrives,FLPSetDrives },
    { "drivespeed",1,16,FLPGetSpeed,FLPSetSpeed },
    { "display",50,60,SETGetDisplay,SETSetDisplay },
    { "volume",0,100,SETGetVolume,SETSetVolume },
    { "stereo",0,100,AUDGetSeparation,AUDSetSeparation },
    { "firstport",0,2,INPGetFirstPort,INPSetFirstPort },                            // The first joystick's port, less 1, or 2 for both
    { "keyjoystick",0,1,INPGetKeyJoystick,INPSetKeyJoystick }
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read only what the display is to be, before it is started.
 */
void SETReadDisplay(void) {
    char data[FILE_SIZE+1];
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return;
    const int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    DSPSetRefresh((strstr(data,"display 50") != NULL) ? 50 : 60);
    trying = strstr(data,"trydisplay 1") != NULL && DSPGetRefresh() == 50;
}

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 */
void SETLoad(void) {
    char data[FILE_SIZE+1];
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        char *value = strchr(line,' ');
        if (value == NULL) continue;
        *value++ = '\0';
        const int number = atoi(value);
        if (strncmp(line,"df",2) == 0 && line[2] >= '0' && line[2] < '4' && value[0] != '\0' && !FLPInsert(line[2] - '0',value)) LOG("There is no %s",value);
        if (strncmp(line,"hd",2) == 0 && line[2] >= '0' && line[2] < '2' && value[0] != '\0' && !HDFInsert(line[2] - '0',value)) LOG("There is no %s",value);
        if (strcmp(line,"cd") == 0 && value[0] != '\0' && !CDInsert(value)) LOG("There is no %s",value);
        for (int i = 0;i < SETTINGS;i++)
            if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) settings[i].set(number);
    }
    if (trying) { display = 60;SETSave(); }
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    for (int i = 0;i < FLP_DRIVES;i++) if (FLPWhere(i)[0] == '/') size += snprintf(data + size,sizeof(data) - size,"df%d %s\n",i,FLPWhere(i));
    for (int i = 0;i < HDF_DRIVES;i++) if (HDFWhere(i)[0] == '/') size += snprintf(data + size,sizeof(data) - size,"hd%d %s\n",i,HDFWhere(i));
    if (CDWhere()[0] == '/') size += snprintf(data + size,sizeof(data) - size,"cd %s\n",CDWhere());
    if (tryNext) size += snprintf(data + size,sizeof(data) - size,"trydisplay 1\n");
    if (size >= (int)sizeof(data)) return false;
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory("/software/amiga-1200");
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
