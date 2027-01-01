// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, disks, and the settings.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen or F12 opens it, over the Amiga's display, and the Amiga stops (and is silent) while it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Delete                          Take the disk out
//          A letter, in a list             The next that starts with it
//          Print Screen, F12 or Escape     Close it
//
//      The keyboard's handler only puts keys in a queue. They are used by the task that runs the Amiga, so
//      nothing changes in the middle of a frame. (From the C128's.)
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "input.h"
#include "amiga_module.h"
#include "floppy_module.h"
#include "gayle_module.h"
#include "folder_module.h"
#include "akiko_module.h"
#include "paula_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"
#ifndef RUNTIME
#include "esp_system.h"
#endif

#define COLUMNS         (60)                                                        // Characters across
#define ROWS            (29)                                                        // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (22)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of files
#define MAX_ENTRIES     (2560)
#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)                                                 // A character's size
#define CELL_HEIGHT     (8 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_WIDTH)                                // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_HEIGHT)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define CD_DRIVE        (FLP_DRIVES + HDF_DRIVES)                                   // After those, for choosing a file
#define KEYS            (16)                                                        // In the queue, a power of 2

#define COLOUR_BORDER   (0x404040)
#define COLOUR_PAPER    (0x101018)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFD800)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;


static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool wasPaused = false;                                                      // Before it was opened
static int selected = 0;
static uint8_t keyQueue[KEYS];                                                      // From the keyboard's handler
static uint32_t keysIn = 0,keysOut = 0;
static bool browsing = false;                                                       // Choosing a file
static int browsingFor = 0;                                                         // Which drive, 0 to 3, a hard drive, or the CD
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "";                                   // Where it is looking
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

static void _Open(void);
static void _Close(void);

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _Reset(void) { _Close();AMIReset(false); }
static void _PowerOff(void) { _Close();AMIReset(true); }

static const char *_Last(const char *name) {                                        // Without its directory
    const char *slash = strrchr(name,'/');
    return (slash == NULL || slash[1] == '\0') ? name : slash + 1;
}

/**
 * @brief      A name in so many characters : a long one loses its middle, as which disk it is comes last.
 */
static void _Shorten(char *to,const char *name,int size) {
    const int length = strlen(name);
    if (length <= size) { strcpy(to,name);return; }
    const int end = size * 2 / 5,start = size - end - 2;
    sprintf(to,"%.*s..%s",start,name,name + length - end);
}

static void _Disk(int n,char *buffer,int size) {
    if (n >= FLPGetDrives()) { snprintf(buffer,size,"No drive");return; }
    if (FLPWhere(n)[0] == '\0') { snprintf(buffer,size,"Empty");return; }
    _Shorten(buffer,_Last(FLPWhere(n)),COLUMNS - VALUE_COLUMN);
}
static void _Disk0(char *buffer,int size) { _Disk(0,buffer,size); }
static void _Disk1(char *buffer,int size) { _Disk(1,buffer,size); }
static void _Disk2(char *buffer,int size) { _Disk(2,buffer,size); }
static void _Disk3(char *buffer,int size) { _Disk(3,buffer,size); }
static void _NextDisk(int n) { if (!FLPNextDisk(n)) _Say("There is no other disk with it"); }
static void _Next0(int direction) { _NextDisk(0); }
static void _Next1(int direction) { _NextDisk(1); }
static void _Next2(int direction) { _NextDisk(2); }
static void _Next3(int direction) { _NextDisk(3); }

static void _HardDrive(int n,char *buffer,int size) {
    if (HDFWhere(n)[0] == '\0') { snprintf(buffer,size,"None");return; }
    _Shorten(buffer,_Last(HDFWhere(n)),COLUMNS - VALUE_COLUMN);
}
static void _HardDrive0(char *buffer,int size) { _HardDrive(0,buffer,size); }
static void _HardDrive1(char *buffer,int size) { _HardDrive(1,buffer,size); }

static void _CD(char *buffer,int size) {
    if (CDWhere()[0] == '\0') { snprintf(buffer,size,"None");return; }
    _Shorten(buffer,_Last(CDWhere()),COLUMNS - VALUE_COLUMN);
}

static int newSize = 50;                                                            // Megabytes
static void _New(char *buffer,int size) { snprintf(buffer,size,"%dM",newSize); }
static void _ChangeNew(int direction) {
    static const int sizes[] = { 10,20,50,100,200,500 };
    int i = 0;
    while (i < 5 && sizes[i] < newSize) i++;
    newSize = sizes[(i + direction + 6) % 6];
}
static void _MakeNew(void) {                                                        // The first name that isn't there
    char name[48];
    FSOBJECTINFO info;
    int n = 1;
    do snprintf(name,sizeof(name),"/software/amiga-1200/drive%d.hdf",n++); while (FSStatus(name,&info) == 0 && n < 100);
    FSCreateDirectory("/software");FSCreateDirectory("/software/amiga-1200");
    if (!HDFCreate(name,newSize)) { _Say("It can't be made");return; }
    for (int i = 0;i < HDF_DRIVES;i++) if (HDFWhere(i)[0] == '\0' && HDFInsert(i,name)) { settingsChanged = true;_Say("Restart it, then format DH%d with Workbench",i);return; }
    _Say("%s has been made",name);
}

static void _Folder(char *buffer,int size) { snprintf(buffer,size,"%s",FOLIsWanted() ? FOL_DIRECTORY " is SD0" : "No"); }
static void _ChangeFolder(int direction) { FOLSetWanted(!FOLIsWanted());_Say("Turn it off and on now"); }

static void _Drives(char *buffer,int size) { snprintf(buffer,size,"%d",FLPGetDrives()); }
static void _ChangeDrives(int direction) { FLPSetDrives((FLPGetDrives() - 1 + direction + 4) % 4 + 1);_Say("Restart it now"); }
static void _DriveSpeed(char *buffer,int size) { if (FLPGetSpeed() == 1) snprintf(buffer,size,"As a real one"); else snprintf(buffer,size,"%d times",FLPGetSpeed()); }
static void _ChangeDriveSpeed(int direction) { const int s = FLPGetSpeed();FLPSetSpeed(direction > 0 ? (s >= 8 ? 1 : s * 2) : (s <= 1 ? 8 : s / 2)); }

static void _Machine(char *buffer,int size) { snprintf(buffer,size,"%s",(AMIGetModel() == 500) ? "A500, for older games" : (AMIGetModel() == 32) ? "CD32" : "A1200"); }
static void _ChangeMachine(int direction) {
    static const int models[] = { 1200,500,32 };
    static const char *names[] = { "A1200","A500","CD32" };
    int i = 0;
    while (i < 2 && models[i] != AMIGetModel()) i++;
    for (int n = 0;n < 2;n++) {                                                     // One whose ROM isn't there is passed over
        i = (i + direction + 3) % 3;
        if (APPChangeModel(models[i])) { _Say("It is now a%s %s, just turned on",(models[i] == 32) ? "" : "n",names[i]);return; }
    }
    _Say("The others' ROMs aren't in /systems/roms/amiga-1200");
}

static void _Television(char *buffer,int size) { snprintf(buffer,size,"%s",AMIGetNTSC() ? "NTSC, 60Hz" : "PAL, 50Hz"); }
static void _ChangeTelevision(int direction) { AMISetNTSC(!AMIGetNTSC());_Say("Turn it off and on now"); }
static void _Fast(char *buffer,int size) { if (AMIGetFast() == 0) snprintf(buffer,size,"None"); else snprintf(buffer,size,"%dM",(int)(AMIGetFast() >> 20)); }
static void _Chip(char *buffer,int size) { snprintf(buffer,size,"%s",(AMIGetModel() != 500) ? "2M" : (AMIGetChip() == 1024) ? "1M, and 512K more" : "512K, and 512K more"); }
static void _ChangeChip(int direction) {
    if (AMIGetModel() != 500) { _Say("Only the A500's can be changed");return; }
    AMISetChip(AMIGetChip() == 1024 ? 512 : 1024);_Say("Turn it off and on now");
}
static void _ChangeFast(int direction) {
    static const int sizes[] = { 0,1,2,4,8 };
    int i = 0;
    while (i < 4 && sizes[i] < (AMIGetFast() >> 20)) i++;
    AMISetFast(sizes[(i + direction + 5) % 5] << 20);_Say("Turn it off and on now");
}

static void _Turbo(char *buffer,int size) { if (AMIGetTurbo() == 1) snprintf(buffer,size,"%s",(AMIGetModel() == 500) ? "68000, 7MHz" : "68020, 14MHz"); else snprintf(buffer,size,"%d times as quick",AMIGetTurbo()); }
static void _ChangeTurbo(int direction) { const int t = AMIGetTurbo();AMISetTurbo(direction > 0 ? (t >= 8 ? 1 : t * 2) : (t <= 1 ? 8 : t / 2)); }

#ifndef RUNTIME
#define TRY_US          (15000000)                                                  // How long 50Hz has to be kept

static bool sure = false;
static void _Display(char *buffer,int size) { snprintf(buffer,size,"%dHz",DSPGetRefresh()); }
static void _SwitchDisplay(void) {
    if (!sure) { sure = true;_Say("RETURN again : the board restarts, %dHz",110 - DSPGetRefresh());return; }
    if (!SETTryDisplay()) { _Say("It can't be saved");return; }
    esp_restart();
}

/**
 * @brief      50Hz is being tried : go back to 60Hz, if nobody says that they can see it.
 */
static void _Trying(void) {
    static uint64_t start = 0;
    static int said = -1;
    if (start == 0) { start = COMClockMicroseconds();_Open(); }
    const int left = (int)((int64_t)(start + TRY_US - COMClockMicroseconds()) / 1000000);
    if (left < 0) esp_restart();
    if (left != said) { said = left;changed = true;_Say("50Hz. RETURN keeps it : %d",left); }
}
#endif


static void _Speed(char *buffer,int size) {
    const int speed = AMIGetSpeed();
    if (speed > 1) snprintf(buffer,size,"%d times",speed);                          // (-speed or control.py)
    else snprintf(buffer,size,"%s",(speed == 0) ? "Flat out" : "Normal");
}
static void _ChangeSpeed(int direction) { AMISetSpeed(AMIGetSpeed() == 1 ? 0 : 1); }

static void _Volume(char *buffer,int size) { snprintf(buffer,size,"%d%%",SETGetVolume()); }
static void _ChangeVolume(int direction) { SETSetVolume((SETGetVolume() / 10 * 10 + direction * 10 + 110) % 110); }
static void _Stereo(char *buffer,int size) { snprintf(buffer,size,"%d%%",AUDGetSeparation()); }
static void _ChangeStereo(int direction) { AUDSetSeparation((AUDGetSeparation() / 10 * 10 + direction * 10 + 110) % 110); }

static void _Pads(char *buffer,int size) { if (INPGetFirstPort() == 2) snprintf(buffer,size,"Both ports"); else snprintf(buffer,size,"Port %d",INPGetFirstPort() + 1); }
static void _ChangePads(int direction) { INPSetFirstPort((INPGetFirstPort() + direction + 3) % 3); }
static void _Keys(char *buffer,int size) { snprintf(buffer,size,"%s",INPGetKeyJoystick() ? "Joystick : arrows, Right Ctrl, Right Alt" : "Keys"); }
static void _ChangeKeys(int direction) { INPSetKeyJoystick(!INPGetKeyJoystick()); }

static void _Browse(int what);
static void _Browse0(void) { _Browse(0); }
static void _Browse1(void) { _Browse(1); }
static void _Browse2(void) { _Browse(2); }
static void _Browse3(void) { _Browse(3); }
static void _Browse4(void) { _Browse(4); }
static void _Browse5(void) { _Browse(5); }
static void _Browse6(void) { _Browse(6); }

static const ITEM items[] = {
    { "DF0",_Disk0,_Next0,_Browse0 },
    { "DF1",_Disk1,_Next1,_Browse1 },
    { "DF2",_Disk2,_Next2,_Browse2 },
    { "DF3",_Disk3,_Next3,_Browse3 },
    { "Drives",_Drives,_ChangeDrives,NULL },
    { "Drives' speed",_DriveSpeed,_ChangeDriveSpeed,NULL },
    { "Hard drive 0",_HardDrive0,NULL,_Browse4 },
    { "Hard drive 1",_HardDrive1,NULL,_Browse5 },
    { "CD",_CD,NULL,_Browse6 },
    { "Directory drive",_Folder,_ChangeFolder,NULL },
    { "New hard drive",_New,_ChangeNew,_MakeNew },
    { NULL,NULL,NULL,NULL },
    { "Restart",NULL,NULL,_Reset },
    { "Off and on again",NULL,NULL,_PowerOff },
    { "Machine",_Machine,_ChangeMachine,NULL },
    { "Television",_Television,_ChangeTelevision,NULL },
    { "Chip RAM",_Chip,_ChangeChip,NULL },
    { "Fast RAM",_Fast,_ChangeFast,NULL },
    { "Processor",_Turbo,_ChangeTurbo,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    #ifndef RUNTIME
    { "Display",_Display,NULL,_SwitchDisplay },
    #endif
    { "First gamepad",_Pads,_ChangePads,NULL },
    { "Arrow keys",_Keys,_ChangeKeys,NULL },
    { "Volume",_Volume,_ChangeVolume,NULL },
    { "Stereo",_Stereo,_ChangeStereo,NULL },
    { "Close",NULL,NULL,_Close }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

/**
 * @brief      Only an A1200 has hard drives, and only a CD32 a CD. With both there would be more lines than there is room for.
 */
static bool _IsShown(const ITEM *item) {
    const int model = AMIGetModel();
    if (item->choose == _Browse6) return model == 32;
    return model == 1200 || (item->choose != _Browse4 && item->choose != _Browse5 && item->choose != _MakeNew);
}

// *******************************************************************************************
//
//                                       Choosing a file
//
// *******************************************************************************************

//
//      It lists the directories and the disks, and "(no disk)". A ZIP with several puts the next ones in the drives after it.
//      The Amiga isn't reset : a disk can be changed in the middle of a game.
//
#define NO_DISK         "(no disk)"

static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static const char *_Where(int what) { return (what == CD_DRIVE) ? CDWhere() : (what < FLP_DRIVES) ? FLPWhere(what) : HDFWhere(what - FLP_DRIVES); }

static bool _IsWanted(const char *name) {
    static const char *disks[] = { ".adf",".adz",".zip",".gz",NULL },*drives[] = { ".hdf",".hda",".img",NULL },*discs[] = { ".cue",".iso",NULL };
    const char **types = (browsingFor < FLP_DRIVES) ? disks : (browsingFor == CD_DRIVE) ? discs : drives;
    const char *type = strrchr(name,'.');
    if (type == NULL) return false;
    for (const char **t = types;*t != NULL;t++) if (strcasecmp(type,*t) == 0) return true;
    return false;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    _AddEntry(NO_DISK,false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsWanted(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static void _Browse(int what) {
    static char last[FS_MAXFILENAMESIZE+1] = "/";                                   // Where it was
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    FSOBJECTINFO info;
    if (directory[0] != '\0') strcpy(last,directory);
    else if (FSStatus("/software/amiga-1200",&info) == 0) strcpy(last,"/software/amiga-1200");
    browsingFor = what;
    if (_Where(what)[0] == '/' && strlen(_Where(what)) < sizeof(last)) {            // It starts where the disk is
        strcpy(last,_Where(what));
        char *slash = strrchr(last,'/');
        slash[(slash == last) ? 1 : 0] = '\0';
    }
    strcpy(directory,last);
    browsing = true;
    _ReadDirectory();
    for (int i = 0;i < entryCount;i++) {                                            // and on it
        const char *name = _Last(_Where(what));
        const int length = strlen(entries[i].name);
        if (strncmp(name,entries[i].name,length) == 0 && (name[length] == '\0' || name[length] == '#')) entry = i;
    }
}

/**
 * @brief      Put a disk in, and the others of its ZIP in the drives after it, if they are empty or were from a ZIP.
 */
static bool _Insert(int n,const char *name) {
    if (n >= FLPGetDrives()) { FLPSetDrives(n + 1);_Say("Restart it, for DF%d",n); }
    if (!FLPInsert(n,name)) return false;
    const int count = FLPCountDisks(name);
    for (int i = 1;i < count && n + i < FLPGetDrives();i++) {
        char other[FS_MAXFILENAMESIZE + 16];
        if (FLPWhere(n + i)[0] != '\0' && strchr(FLPWhere(n + i),'#') == NULL) break;
        snprintf(other,sizeof(other),"%s#%d",name,i + 1);
        if (!FLPInsert(n + i,other)) break;
    }
    if (count > 1) _Say("%d disks. F11 puts the next in DF0",count);
    return true;
}

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    if (entryCount == 0) return;
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (browsingFor == CD_DRIVE) {
        if (!CDInsert((strcmp(e->name,NO_DISK) == 0) ? NULL : name)) { _Say("It can't be used");return; }
        if (AMIGetModel() != 32) _Say("Only a CD32 has a CD drive : change the machine");
    } else if (browsingFor >= FLP_DRIVES) {
        if (!HDFInsert(browsingFor - FLP_DRIVES,(strcmp(e->name,NO_DISK) == 0) ? NULL : name)) { _Say("It can't be used, or it is the other one");return; }
        _Say("Restart it now");
    } else if (strcmp(e->name,NO_DISK) == 0) FLPInsert(browsingFor,NULL);
    else if (!_Insert(browsingFor,name)) { _Say("It can't be used");return; }
    settingsChanged = true;browsing = false;
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_HEIGHT) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_WIDTH) * DSP_BYTES_PER_PIXEL;
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E ? '?' : c) - 0x20) * 5;
    for (int line = 0;line < CELL_HEIGHT;line++) {
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_WIDTH;i++) {
            const bool on = i / SCALE < 5 && (glyph[i / SCALE] & (1 << (line / SCALE)));
            const uint32_t colour = on ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    static int rows[ITEMS];                                                         // Where each is
    static const char *titles[] = { "DF0","DF1","DF2","DF3","Hard drive 0","Hard drive 1","CD" };
    const char *title = !browsing ? (AMIGetModel() == 500 ? "Amiga 500" : AMIGetModel() == 32 ? "Amiga CD32" : "Amiga 1200") : titles[browsingFor];
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    _Print(0,(COLUMNS - (int)strlen(title)) / 2,title);
    if (browsing) {
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            char name[COLUMNS + 1];
            _Shorten(name,entries[top + i].name,COLUMNS - 3);
            _Print(FIRST_ROW + i,1,name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,strlen(name) + 1,"/");
        }
        if (entryCount == 0) _Print(FIRST_ROW,1,"Nothing here");
    }
    for (int i = 0,row = FIRST_ROW;i < ITEMS && !browsing;i++) {
        if (!_IsShown(&items[i])) continue;
        rows[i] = row++;
        if (items[i].name == NULL) continue;
        _Print(rows[i],1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(rows[i],column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    const char *prompt = browsing ? "RETURN chooses, ESC goes back, a letter goes to it" : items[selected].choose == _MakeNew ? "Right for its size, RETURN makes it" : items[selected].choose != NULL && items[selected].change != NULL ? "RETURN chooses a disk, right the next, DELETE takes it out" : "RETURN or arrows change, ESC closes";
    _Print(ROWS - 1,(COLUMNS - (int)strlen(prompt)) / 2,prompt);

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == (browsing ? FIRST_ROW + entry - top : rows[selected]);
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t ink = isOther ? COLOUR_OTHER : lit ? COLOUR_PAPER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = lit ? COLOUR_INK : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_HEIGHT,CELL_HEIGHT);
    }
    if (drawBox) DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

static void _Open(void) {
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    wasPaused = AMIIsPaused();
    AMIPause(true);SNDMute(true);
}

static void _Close(void) {
    if (!open) return;
    open = browsing = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    AMIPause(wasPaused);SNDMute(wasPaused);
    if (DSPGetFrameBuffer() != NULL) {                                              // (The picture may not cover it.)
        DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,0);
        DSPFlush(BOX_Y,BOX_HEIGHT);
    }
    AMIDrawNextFrame();                                                             // (All of it)
}

/**
 * @brief      A key, when the list of files is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;break;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // Files, or directories if there are none
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key, when the menu is.
 */
static void _MenuKey(uint8_t code) {
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    #ifndef RUNTIME
    if (code != KEY_ENTER && code != KEY_KPENTER) sure = false;
    #endif
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL || !_IsShown(&items[selected]));
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_DELETE:
            if (selected < FLP_DRIVES) { FLPInsert(selected,NULL);settingsChanged = true; }
            if (item->choose == _Browse6) { CDInsert(NULL);settingsChanged = true; }
            break;
        case KEY_ESC:
            _Close();break;
    }
}

/**
 * @brief      Use any keys pressed, and draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the Amiga is stopped.
 */
bool MENUpdate(void) {
    #ifndef RUNTIME
    if (SETIsTrying()) _Trying();
    #endif
    while (keysOut != __atomic_load_n(&keysIn,__ATOMIC_ACQUIRE)) {
        const uint8_t code = keyQueue[keysOut++ % KEYS];
        #ifndef RUNTIME
        if (SETIsTrying()) {
            if (code == KEY_ENTER || code == KEY_KPENTER) { SETKeepDisplay();settingsChanged = true;_Close(); }
            continue;
        }
        #endif
        if (code == KEY_SYSRQ || code == KEY_F12) { if (open) _Close(); else _Open(); }
        else if (open) {
            changed = true;message[0] = '\0';
            if (browsing) _BrowseKey(code); else _MenuKey(code);
        }
    }
    if (open && changed) { changed = false;_Draw(); }
    return open;
}

/**
 * @brief      A key has been pressed (in the keyboard's handler).
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it is for the menu, and the Amiga shouldn't have it.
 */
bool MENKey(uint8_t code) {
    if (!open && code != KEY_SYSRQ && code != KEY_F12) return false;
    keyQueue[keysIn % KEYS] = code;
    __atomic_store_n(&keysIn,keysIn + 1,__ATOMIC_RELEASE);
    return true;
}
