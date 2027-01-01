// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      folder.c
//      Purpose :   A directory on the storage, as one of the Amiga's drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is a board that Kickstart finds by autoconfig, 64K long. Its first half is a ROM (rom/folder.asm), which adds the drive
//      SD0 and has the process that AmigaDOS sends its packets to. The other half is registers. The process writes a packet's
//      address to one of them, and it is answered here, by reading and writing the Amiga's memory, before its next instruction.
//
//      Its files are the ones in /software/amiga-1200/drive, with nothing packed or encoded. folder_names.c has what FAT can't manage.
//
//      Reading and writing take the time a quick hard drive would, a piece at a time, so that music and pictures go on. The
//      process counts for a while, and asks again for the rest.
//
//      On the board a card can take longer to write than there is in a frame. So there a task on core 1 does the packets, and
//      the process is told to ask again until it has finished. The Amiga goes on meanwhile.
//

#include <string.h>
#include <stdlib.h>
#include "folder_local.h"
#include "cpu_module.h"
#include "chipset_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#endif

extern const uint8_t folderROM[];
extern const uint32_t folderROM_size;

#define BOARD_SIZE          (0x10000)
#define PIECE               (4096)                                                  // Read or written at once,
#define PIECE_MS            (2)                                                     // and how long it takes

//
//      The registers. The first three are written, and the others read (rom/folder.asm)
//
enum { REG_PACKET = 0x8000,REG_SPARE = 0x8004,REG_VOLUME = 0x8008,REG_FREE = 0x8010,REG_USED = 0x8014,REG_MORE = 0x8018,REG_CANBOOT = 0x801C,REG_DATE = 0x8020,REG_NAME = 0x8030 };

//
//      AmigaDOS's errors
//
enum { ERR_NONE = 0,ERR_MEMORY = 103,ERR_IN_USE = 202,ERR_EXISTS = 203,ERR_NOT_FOUND = 205,ERR_UNKNOWN = 209,ERR_BAD_NAME = 210,ERR_BAD_LOCK = 211,ERR_WRONG_TYPE = 212,
       ERR_NOT_EMPTY = 216,ERR_SEEK = 219,ERR_COMMENT = 220,ERR_FULL = 221,ERR_DELETE_PROTECTED = 222,ERR_WRITE_PROTECTED = 223,ERR_READ_PROTECTED = 224,ERR_NO_MORE = 232 };

#define YES                 (0xFFFFFFFF)                                            // DOSTRUE
#define BIT_DELETE          (1)                                                     // Protection : these mean that it can't be
#define BIT_WRITE           (4)
#define BIT_READ            (8)

static uint8_t *board = NULL;
static bool isWanted = false,isThere = false;
static uint32_t spare = 0,volume = 0,port = 0;

// *******************************************************************************************
//
//                                      The Amiga's memory
//
// *******************************************************************************************

static uint32_t _Read8(uint32_t a) {
    const uint8_t *p = cpu.readPage[(a >> 16) & 0xFF];
    return (p == NULL) ? 0 : p[(a & 0xFFFF) ^ 1];
}
static void _Write8(uint32_t a,uint32_t d) {
    uint8_t *p = cpu.writePage[(a >> 16) & 0xFF];
    if (p != NULL) p[(a & 0xFFFF) ^ 1] = d;
}
static uint32_t _Read32(uint32_t a) { return (_Read8(a) << 24) | (_Read8(a + 1) << 16) | (_Read8(a + 2) << 8) | _Read8(a + 3); }
static void _Write32(uint32_t a,uint32_t d) { _Write8(a,d >> 24);_Write8(a + 1,d >> 16);_Write8(a + 2,d >> 8);_Write8(a + 3,d); }
static void _WriteString(uint32_t a,const char *s) {                                // As BCPL has them, the length first
    const int n = strlen(s);
    _Write8(a,n);
    for (int i = 0;i < n;i++) _Write8(a + 1 + i,s[i]);
    _Write8(a + 1 + n,0);
}
static void _ReadString(uint32_t bcpl,char *s,int size) {
    const uint32_t a = bcpl << 2;
    int n = (bcpl == 0) ? 0 : _Read8(a);
    if (n >= size) n = size - 1;
    for (int i = 0;i < n;i++) s[i] = _Read8(a + 1 + i);
    s[n] = '\0';
}
static void _SetRegister(int reg,uint32_t v) { *(uint16_t *)(board + reg) = v >> 16;*(uint16_t *)(board + reg + 2) = v; }

// *******************************************************************************************
//
//                                      Locks and files
//
// *******************************************************************************************

//
//      A path here is on the storage, from its root. The drive's own is FOL_DIRECTORY.
//
typedef struct _Listing {
    int count,room;
    FSOBJECTINFO *entry;                                                            // One with no name has gone
} LISTING;

typedef struct _Lock {
    struct _Lock *next;
    uint32_t address;                                                               // The Amiga's FileLock
    bool isExclusive;
    LISTING *listing;                                                               // What it has been asked to list
    char path[];
} LOCK;

typedef struct _File {
    struct _File *next;
    uint32_t number;                                                                // What its FileHandle has
    int32_t handle;                                                                 // The storage's, or -1 : it isn't open there just now
    uint32_t position,size,used;
    bool isExclusive,canWrite,hasWritten;
    char path[];
} OPENFILE;

#define MOST_OPEN           (5)                                                     // On the storage at once : it has 14 for everything

static LOCK *locks = NULL;
static OPENFILE *files = NULL;
static uint32_t lastNumber = 0,uses = 0;
static uint8_t *piece = NULL;

static void _FreeListing(LISTING *l) { if (l != NULL) { free(l->entry);free(l); } }

static LOCK *_FindLock(uint32_t bcpl) {
    for (LOCK *l = locks;l != NULL;l = l->next) if (l->address == bcpl << 2) return l;
    return NULL;
}
static OPENFILE *_FindFile(uint32_t number) {
    for (OPENFILE *f = files;f != NULL;f = f->next) if (f->number == number) return f;
    return NULL;
}

static void _CloseStorage(OPENFILE *f) { if (f->handle >= 0) { FSClose(f->handle);f->handle = -1; } }

/**
 * @brief      Have it open on the storage, and at its place. Another is closed there if there are too many.
 */
static bool _Ready(OPENFILE *f) {
    f->used = ++uses;
    if (f->handle < 0) {
        int count = 0;
        OPENFILE *oldest = NULL;
        for (OPENFILE *o = files;o != NULL;o = o->next) if (o->handle >= 0) { count++;if (oldest == NULL || o->used < oldest->used) oldest = o; }
        if (count >= MOST_OPEN) _CloseStorage(oldest);
        f->handle = FSOpenMode(f->path,f->canWrite ? (FSMODE_READ | FSMODE_WRITE) : FSMODE_READ);
        if (f->handle < 0) return false;
    }
    return FSSeek(f->handle,f->position) >= 0;
}

static bool _IsInUse(const char *path,bool isExclusive) {                           // Would wanting it this way not be allowed ?
    for (LOCK *l = locks;l != NULL;l = l->next) if ((isExclusive || l->isExclusive) && strcasecmp(l->path,path) == 0) return true;
    for (OPENFILE *f = files;f != NULL;f = f->next) if ((isExclusive || f->isExclusive) && strcasecmp(f->path,path) == 0) return true;
    return false;
}

//
//      Packets that are being answered. result2 is the error, or 0.
//
static uint32_t result2;
static uint32_t _Fail(int error) { result2 = error;return 0; }
static uint32_t _FailStorage(int32_t e) {
    return _Fail(e == FSERR_EXIST ? ERR_NOT_FOUND : e == FSERR_FOUND ? ERR_EXISTS : e == FSERR_BADNAME ? ERR_BAD_NAME : e == FSERR_PROTECTED ? ERR_WRITE_PROTECTED : e == FSERR_TOOMANY ? ERR_MEMORY : ERR_FULL);
}

/**
 * @brief      Where a name is, from a lock (0 is the root) : "directory/name", and a / with nothing before it is the parent. A disk's name before
 *             it is only what was typed, as AmigaDOS has found the lock for it ("C:Dir"). With nothing before the : it is the root.
 */
static bool _Path(uint32_t lock,const char *name,char *path) {
    const LOCK *l = _FindLock(lock);
    if (lock != 0 && l == NULL) { _Fail(ERR_BAD_LOCK);return false; }
    const char *colon = strrchr(name,':');
    strcpy(path,(l != NULL && colon != name) ? l->path : FOL_DIRECTORY);
    if (colon != NULL) name = colon + 1;
    while (*name != '\0') {
        const int n = strcspn(name,"/");
        if (n == 0) {
            if (strcmp(path,FOL_DIRECTORY) == 0) { _Fail(ERR_NOT_FOUND);return false; }
            *strrchr(path,'/') = '\0';
            name++;continue;
        }
        char part[NAME_SIZE];
        const int length = strlen(path);
        if (n >= NAME_SIZE) { _Fail(ERR_BAD_NAME);return false; }
        memcpy(part,name,n);part[n] = '\0';path[length] = '/';
        if (length + 6 >= PATH_SIZE || !NAMToStorage(part,path + length + 1,PATH_SIZE - length - 1)) { _Fail(ERR_BAD_NAME);return false; }
        name += n;if (*name == '/') name++;
    }
    return true;
}

static bool _PathOf(uint32_t lock,uint32_t bcplName,char *path) {
    char name[256];
    _ReadString(bcplName,name,sizeof(name));
    return _Path(lock,name,path);
}

static bool _IsRoot(const char *path) { return strcmp(path,FOL_DIRECTORY) == 0; }

/**
 * @brief      What is there. It corrects the path's last name to the one it has.
 */
static bool _Status(char *path,FSOBJECTINFO *info) {
    if (_IsRoot(path)) { memset(info,0,sizeof(*info));info->isDirectory = true;return true; }
    const int32_t e = FSStatus(path,info);
    if (e < 0) { _FailStorage(e);return false; }
    char *slash = strrchr(path,'/');
    if (strcasecmp(slash + 1,info->name) == 0) strcpy(slash + 1,info->name);
    return true;
}

static uint32_t _NewLock(const char *path,bool isExclusive) {
    LOCK *l = (spare == 0) ? NULL : malloc(sizeof(LOCK) + strlen(path) + 1);
    if (l == NULL) return _Fail(ERR_MEMORY);
    strcpy(l->path,path);
    l->address = spare;l->isExclusive = isExclusive;l->listing = NULL;
    l->next = locks;locks = l;
    spare = 0;_SetRegister(REG_USED,1);
    static uint32_t key = 0;
    _Write32(l->address,0);_Write32(l->address + 4,++key);_Write32(l->address + 8,isExclusive ? YES : (uint32_t)-2); // FileLock : next, key, access,
    _Write32(l->address + 12,port);_Write32(l->address + 16,volume);                // port and volume
    return l->address >> 2;
}

static void _FreeLock(LOCK *lock) {
    for (LOCK **p = &locks;*p != NULL;p = &(*p)->next) if (*p == lock) { *p = lock->next;break; }
    _SetRegister(REG_FREE,lock->address);
    _FreeListing(lock->listing);free(lock);
}

static uint32_t _Lock(uint32_t from,uint32_t name,uint32_t mode) {
    char path[PATH_SIZE];
    FSOBJECTINFO info;
    const bool isExclusive = mode == YES;
    if (!_PathOf(from,name,path) || !_Status(path,&info)) return 0;
    if (_IsInUse(path,isExclusive)) return _Fail(ERR_IN_USE);
    return _NewLock(path,isExclusive);
}

static uint32_t _Parent(const char *path) {
    char parent[PATH_SIZE];
    if (_IsRoot(path)) return 0;                                                    // (Not an error)
    strcpy(parent,path);*strrchr(parent,'/') = '\0';
    return _NewLock(parent,false);
}

// *******************************************************************************************
//
//                                          Listing
//
// *******************************************************************************************

static void _Date(const FSOBJECTINFO *info,uint32_t a) {                            // FAT's date, as days since 1978
    static const int before[] = { 0,31,59,90,120,151,181,212,243,273,304,334 };
    const int year = 1980 + (info->date >> 9),month = (info->date >> 5) & 15,day = info->date & 31;
    int days = (year - 1978) * 365 + (year - 1977) / 4 + before[(month + 11) % 12] + ((day == 0) ? 0 : day - 1);
    if (year % 4 == 0 && month > 2) days++;                                         // (1980 to 2099)
    _Write32(a,days);_Write32(a + 4,(info->time >> 11) * 60 + ((info->time >> 5) & 63));_Write32(a + 8,(info->time & 31) * 100);
}

static bool _FillInfo(uint32_t fib,const char *path,const FSOBJECTINFO *info,uint32_t key) { // A FileInfoBlock
    char name[NAME_SIZE] = "Files";
    EXTRA extra;
    memset(&extra,0,sizeof(extra));
    if (!_IsRoot(path)) { if (!NAMToAmiga(info->name,name)) return false;EXTGet(path,&extra); }
    const uint32_t type = info->isDirectory ? (_IsRoot(path) ? 1 : 2) : (uint32_t)-3;
    _Write32(fib,key);_Write32(fib + 4,type);
    _WriteString(fib + 8,name);
    _Write32(fib + 116,extra.bits | (info->isProtected ? BIT_WRITE | BIT_DELETE : 0));
    _Write32(fib + 120,type);
    _Write32(fib + 124,info->size);_Write32(fib + 128,(info->size + 511) / 512);
    if (extra.hasDate) for (int i = 0;i < 3;i++) _Write32(fib + 132 + i * 4,extra.date[i]);
    else if (info->date != 0) _Date(info,fib + 132);
    else for (int i = 0;i < 3;i++) _Write32(fib + 132 + i * 4,0);
    _WriteString(fib + 144,extra.comment);
    return true;
}

static LISTING *_List(char *path) {
    LISTING *l = calloc(1,sizeof(LISTING));
    const int32_t directory = (l == NULL) ? -1 : FSOpenDirectory(path);
    if (directory < 0) { free(l);return NULL; }
    FSOBJECTINFO info;
    char name[NAME_SIZE];
    int32_t e;
    while ((e = FSReadDirectory(directory,&info)) != FSERR_EOF && e != FSERR_STORAGE && e != FSERR_SYSTEM) {
        if (e < 0 || info.isHidden || !NAMToAmiga(info.name,name)) continue;
        if (l->count == l->room) {
            FSOBJECTINFO *more = realloc(l->entry,(l->room + 64) * sizeof(FSOBJECTINFO));
            if (more == NULL) break;
            l->entry = more;l->room += 64;
        }
        l->entry[l->count++] = info;
    }
    FSCloseDirectory(directory);
    return l;
}

static void _Gone(const char *path) {                                               // From any list it is in
    const char *slash = strrchr(path,'/');
    for (LOCK *l = locks;l != NULL;l = l->next) {
        if (l->listing == NULL || strlen(l->path) != (size_t)(slash - path) || strncasecmp(l->path,path,slash - path) != 0) continue;
        for (int i = 0;i < l->listing->count;i++) if (strcasecmp(l->listing->entry[i].name,slash + 1) == 0) l->listing->entry[i].name[0] = '\0';
    }
}

static uint32_t _Examine(uint32_t lock,uint32_t fib) {
    LOCK *l = _FindLock(lock);
    char path[PATH_SIZE];
    FSOBJECTINFO info;
    if (lock != 0 && l == NULL) return _Fail(ERR_BAD_LOCK);
    strcpy(path,(l == NULL) ? FOL_DIRECTORY : l->path);
    if (l != NULL) { _FreeListing(l->listing);l->listing = NULL; }                  // The next of them begins it again
    if (!_Status(path,&info)) return 0;
    return _FillInfo(fib << 2,path,&info,0) ? YES : _Fail(ERR_NOT_FOUND);
}

static uint32_t _ExamineNext(uint32_t lock,uint32_t fib) {
    LOCK *l = _FindLock(lock);
    if (l == NULL) return _Fail(ERR_BAD_LOCK);
    if (l->listing == NULL && (l->listing = _List(l->path)) == NULL) return _Fail(ERR_WRONG_TYPE);
    for (uint32_t i = _Read32(fib << 2);i < (uint32_t)l->listing->count;i++) {
        const FSOBJECTINFO *info = &l->listing->entry[i];
        char path[PATH_SIZE + FS_MAXFILENAMESIZE + 2];
        if (info->name[0] == '\0') continue;
        snprintf(path,sizeof(path),"%s/%s",l->path,info->name);
        if (strlen(path) < PATH_SIZE && _FillInfo(fib << 2,path,info,i + 1)) return YES;
    }
    return _Fail(ERR_NO_MORE);
}

static uint32_t _DiskInfo(uint32_t bcpl) {                                          // An InfoData
    const uint32_t a = bcpl << 2;
    static uint32_t free_ = 0,asked = 0;                                            // In K. (It can take the card a while)
    if (asked == 0 || COMClockMicroseconds() / 1000000 - asked > 20) { free_ = FSFreeSpace();asked = COMClockMicroseconds() / 1000000 + 1; }
    const uint32_t most = 0x1F0000;                                                 // Some programs can't count over 2GB
    const uint32_t blocks = most * 2,left = (free_ > most) ? most - 0x10000 : free_;
    _Write32(a,0);_Write32(a + 4,0);_Write32(a + 8,82);                             // No errors, unit 0, and it can be written to
    _Write32(a + 12,blocks);_Write32(a + 16,blocks - left * 2);_Write32(a + 20,512);
    _Write32(a + 24,0x444F5300);_Write32(a + 28,volume);_Write32(a + 32,locks != NULL || files != NULL ? YES : 0);
    return YES;
}

// *******************************************************************************************
//
//                                          Files
//
// *******************************************************************************************

static uint32_t _NewFile(uint32_t fileHandle,const char *path,int32_t handle,bool isExclusive,bool canWrite) {
    OPENFILE *f = malloc(sizeof(OPENFILE) + strlen(path) + 1);
    if (f == NULL) { FSClose(handle);return _Fail(ERR_MEMORY); }
    strcpy(f->path,path);
    f->number = ++lastNumber;f->handle = handle;f->position = 0;f->size = FSSize(handle);f->used = ++uses;
    f->isExclusive = isExclusive;f->canWrite = canWrite;f->hasWritten = false;
    f->next = files;files = f;
    _Write32((fileHandle << 2) + 36,f->number);                                     // fh_Arg1
    return YES;
}

static uint32_t _Open(int type,uint32_t fileHandle,uint32_t lock,uint32_t name) {
    char path[PATH_SIZE];
    FSOBJECTINFO info;
    EXTRA extra;
    const bool isNew = type == 1006;
    int count = 0;
    if (!_PathOf(lock,name,path)) return 0;
    if (_IsRoot(path)) return _Fail(ERR_WRONG_TYPE);
    if (_IsInUse(path,isNew)) return _Fail(ERR_IN_USE);
    const bool exists = _Status(path,&info);
    if (!exists && (result2 != ERR_NOT_FOUND || type == 1005)) return 0;
    result2 = 0;
    if (exists && info.isDirectory) return _Fail(ERR_WRONG_TYPE);
    EXTGet(path,&extra);
    if (exists && type == 1005 && (extra.bits & BIT_READ)) return _Fail(ERR_READ_PROTECTED);
    if (exists && isNew && ((extra.bits & BIT_WRITE) || info.isProtected)) return _Fail(ERR_WRITE_PROTECTED);
    if (exists && isNew && (extra.bits & BIT_DELETE)) return _Fail(ERR_DELETE_PROTECTED);
    const bool canWrite = !info.isProtected || !exists;
    for (OPENFILE *f = files;f != NULL;f = f->next) count += f->handle >= 0;
    if (count >= MOST_OPEN) for (OPENFILE *f = files;f != NULL;f = f->next) if (f->handle >= 0) { _CloseStorage(f);break; }
    const int32_t handle = FSOpenMode(path,(isNew || !exists) ? (FSMODE_READ | FSMODE_WRITE | FSMODE_CREATE) : canWrite ? (FSMODE_READ | FSMODE_WRITE) : FSMODE_READ);
    if (handle < 0) return _FailStorage(handle);
    if (isNew) EXTSet(path,NULL);
    return _NewFile(fileHandle,path,handle,isNew,canWrite);
}

static uint32_t _Close(uint32_t number) {
    OPENFILE *f = _FindFile(number);
    if (f == NULL) return _Fail(ERR_BAD_LOCK);
    _CloseStorage(f);
    if (f->hasWritten) {                                                            // Its date is now, not one that was set
        EXTRA extra;
        EXTGet(f->path,&extra);
        if (extra.hasDate) { extra.hasDate = false;EXTSet(f->path,&extra); }
    }
    for (OPENFILE **p = &files;*p != NULL;p = &(*p)->next) if (*p == f) { *p = f->next;break; }
    free(f);
    return YES;
}

static uint32_t _Seek(uint32_t number,int32_t to,int32_t from) {
    OPENFILE *f = _FindFile(number);
    if (f == NULL) { _Fail(ERR_BAD_LOCK);return YES; }
    const uint32_t was = f->position;
    const int64_t at = (int64_t)((from < 0) ? 0 : (from == 0) ? f->position : f->size) + to;
    if (at < 0 || at > f->size) { _Fail(ERR_SEEK);return YES; }
    f->position = at;
    return was;
}

static uint32_t _SetSize(uint32_t number,int32_t to,int32_t from) {
    OPENFILE *f = _FindFile(number);
    if (f == NULL) { _Fail(ERR_BAD_LOCK);return YES; }
    const int64_t size = (int64_t)((from < 0) ? 0 : (from == 0) ? f->position : f->size) + to;
    if (size < 0) { _Fail(ERR_SEEK);return YES; }
    if (!f->canWrite) { _Fail(ERR_WRITE_PROTECTED);return YES; }
    const uint32_t was = f->position;
    f->position = (size < f->size) ? size : f->size;
    bool ok = _Ready(f);
    if (size < f->size) ok = ok && FSTruncate(f->handle) >= 0;
    memset(piece,0,PIECE);
    for (int64_t left = size - f->size;ok && left > 0;left -= PIECE) {
        const int32_t n = (left < PIECE) ? left : PIECE;
        ok = FSWrite(f->handle,piece,n) == n;
    }
    f->hasWritten = true;
    f->position = was;
    if (!ok) { f->size = FSSize(f->handle);_Fail(ERR_FULL);return YES; }
    f->size = size;if (f->position > f->size) f->position = f->size;
    return size;
}

//
//      Reading and writing go on over several calls. moved : what has been done.
//
static uint32_t moved = 0;

static uint32_t _Move(uint32_t number,uint32_t a,uint32_t length,bool isWriting,bool *isMore) {
    OPENFILE *f = _FindFile(number);
    if (f == NULL) { _Fail(ERR_BAD_LOCK);return YES; }
    if (isWriting && !f->canWrite) { _Fail(ERR_WRITE_PROTECTED);return YES; }
    uint32_t count = length - moved;
    if (!isWriting && count > f->size - f->position) count = f->size - f->position;
    if (count > PIECE) count = PIECE;
    if (count == 0) return moved;
    if (!_Ready(f)) { _Fail(ERR_FULL);return YES; }
    if (isWriting) {
        for (uint32_t i = 0;i < count;i++) piece[i] = _Read8(a + moved + i);
        f->hasWritten = true;
        if (FSWrite(f->handle,piece,count) != (int32_t)count) { f->size = FSSize(f->handle);_Fail(ERR_FULL);return YES; }
    } else {
        const int32_t n = FSRead(f->handle,piece,count);
        if (n < 0) { _Fail(ERR_FULL);return YES; }
        count = n;
        for (uint32_t i = 0;i < count;i++) _Write8(a + moved + i,piece[i]);
    }
    f->position += count;moved += count;
    if (f->position > f->size) f->size = f->position;
    *isMore = count != 0;
    return moved;
}

// *******************************************************************************************
//
//                                  Changing what is there
//
// *******************************************************************************************

static uint32_t _Delete(uint32_t lock,uint32_t name) {
    char path[PATH_SIZE];
    FSOBJECTINFO info;
    EXTRA extra;
    if (!_PathOf(lock,name,path) || !_Status(path,&info)) return 0;
    if (_IsRoot(path)) return _Fail(ERR_WRONG_TYPE);
    if (_IsInUse(path,true)) return _Fail(ERR_IN_USE);
    EXTGet(path,&extra);
    if ((extra.bits & BIT_DELETE) || info.isProtected) return _Fail(ERR_DELETE_PROTECTED);
    if (info.isDirectory) {                                                         // Only what the Amiga can't see is left in it ?
        LISTING *l = _List(path);
        const bool isEmpty = l != NULL && l->count == 0;
        _FreeListing(l);
        if (!isEmpty) return _Fail(ERR_NOT_EMPTY);
        char extras[PATH_SIZE + 8];
        snprintf(extras,sizeof(extras),"%s/.amiga",path);
        EXTForget();FSRemove(extras);
    }
    const int32_t e = FSRemove(path);
    if (e == FSERR_DENIED) return _Fail(info.isDirectory ? ERR_NOT_EMPTY : ERR_DELETE_PROTECTED);
    if (e < 0) return _FailStorage(e);
    EXTSet(path,NULL);_Gone(path);
    return YES;
}

static uint32_t _Rename(uint32_t fromLock,uint32_t fromName,uint32_t toLock,uint32_t toName) {
    char from[PATH_SIZE],to[PATH_SIZE],parent[PATH_SIZE];
    FSOBJECTINFO info,other;
    EXTRA extra;
    if (!_PathOf(fromLock,fromName,from) || !_PathOf(toLock,toName,to) || !_Status(from,&info)) return 0;
    if (_IsRoot(from) || _IsRoot(to)) return _Fail(ERR_WRONG_TYPE);
    const size_t n = strlen(from);
    if (strncasecmp(from,to,n) == 0 && to[n] == '/') return _Fail(ERR_IN_USE);      // Into itself
    strcpy(parent,to);*strrchr(parent,'/') = '\0';
    if (!_Status(parent,&other)) return 0;
    if (!other.isDirectory) return _Fail(ERR_WRONG_TYPE);
    for (OPENFILE *f = files;f != NULL;f = f->next) if (strcasecmp(f->path,from) == 0) return _Fail(ERR_IN_USE);
    for (OPENFILE *f = files;f != NULL;f = f->next) if (strncasecmp(f->path,from,n) == 0 && f->path[n] == '/') return _Fail(ERR_IN_USE);
    EXTGet(from,&extra);
    EXTForget();                                                                    // (It may be of a directory in this one)
    const int32_t e = FSRename(from,to);
    if (e < 0) return _FailStorage(e);
    EXTSet(from,NULL);EXTSet(to,&extra);_Gone(from);EXTForget();
    for (LOCK **p = &locks;*p != NULL;p = &(*p)->next) {                            // Those of it, and in it, have moved too
        LOCK *l = *p;
        if (strncasecmp(l->path,from,n) != 0 || (l->path[n] != '\0' && l->path[n] != '/')) continue;
        LOCK *moves = malloc(sizeof(LOCK) + strlen(to) + strlen(l->path + n) + 1);
        if (moves == NULL) return _Fail(ERR_MEMORY);
        *moves = *l;strcpy(moves->path,to);strcat(moves->path,l->path + n);
        *p = moves;free(l);
    }
    return YES;
}

static uint32_t _MakeDirectory(uint32_t lock,uint32_t name) {
    char path[PATH_SIZE];
    FSOBJECTINFO info;
    if (!_PathOf(lock,name,path)) return 0;
    if (_Status(path,&info)) return _Fail(ERR_EXISTS);
    if (result2 != ERR_NOT_FOUND) return 0;
    result2 = 0;
    const int32_t e = FSCreateDirectory(path);
    return (e < 0) ? _FailStorage(e) : _NewLock(path,true);
}

static uint32_t _SetExtra(int type,uint32_t lock,uint32_t name,uint32_t value) {
    char path[PATH_SIZE],comment[256];
    FSOBJECTINFO info;
    EXTRA extra;
    if (!_PathOf(lock,name,path) || !_Status(path,&info)) return 0;
    if (_IsRoot(path)) return _Fail(ERR_WRONG_TYPE);
    EXTGet(path,&extra);
    if (type == 21) {
        extra.bits = value;
        if (info.isProtected && !(value & (BIT_WRITE | BIT_DELETE))) FSProtect(path,false);
    } else if (type == 28) {
        _ReadString(value,comment,sizeof(comment));
        if (strlen(comment) >= COMMENT_SIZE) return _Fail(ERR_COMMENT);
        strcpy(extra.comment,comment);
    } else { extra.hasDate = true;for (int i = 0;i < 3;i++) extra.date[i] = _Read32(value + i * 4); }
    return EXTSet(path,&extra) ? YES : _Fail(ERR_FULL);
}

static uint32_t _ChangeMode(uint32_t type,uint32_t object,uint32_t mode) {
    const bool isFile = type == 1,isExclusive = isFile ? mode == 1006 : mode == YES;
    LOCK *l = isFile ? NULL : _FindLock(object);
    OPENFILE *f = isFile ? _FindFile(_Read32((object << 2) + 36)) : NULL;
    if (l == NULL && f == NULL) return _Fail(ERR_BAD_LOCK);
    bool *flag = isFile ? &f->isExclusive : &l->isExclusive;
    const bool was = *flag;
    char *path = isFile ? f->path : l->path;
    int others = -1;                                                                // (Not counting itself)
    for (LOCK *o = locks;o != NULL;o = o->next) others += strcasecmp(o->path,path) == 0;
    for (OPENFILE *o = files;o != NULL;o = o->next) others += strcasecmp(o->path,path) == 0;
    if (isExclusive && !was && others > 0) return _Fail(ERR_IN_USE);
    *flag = isExclusive;
    if (l != NULL) _Write32(l->address + 8,isExclusive ? YES : (uint32_t)-2);
    return YES;
}

// *******************************************************************************************
//
//                                          Packets
//
// *******************************************************************************************

static uint32_t _Same(uint32_t a,uint32_t b) {
    const LOCK *la = _FindLock(a),*lb = _FindLock(b);
    return strcasecmp((la == NULL) ? FOL_DIRECTORY : la->path,(lb == NULL) ? FOL_DIRECTORY : lb->path) == 0 ? YES : 0;
}

static uint32_t _Answer(int type,const uint32_t *arg,bool *isMore) {
    LOCK *l;
    OPENFILE *f;
    char path[PATH_SIZE];
    FSOBJECTINFO info;
    switch (type) {
        case 7:     return volume;                                                  // CURRENT_VOLUME
        case 8:     return _Lock(arg[0],arg[1],arg[2]);                             // LOCATE_OBJECT
        case 15:    if ((l = _FindLock(arg[0])) != NULL) _FreeLock(l);return YES;   // FREE_LOCK
        case 16:    return _Delete(arg[0],arg[1]);
        case 17:    return _Rename(arg[0],arg[1],arg[2],arg[3]);
        case 18:    return YES;                                                     // MORE_CACHE
        case 19:    if (arg[0] == 0) return 0;                                      // COPY_DIR : another lock of the same
                    if ((l = _FindLock(arg[0])) == NULL) return _Fail(ERR_BAD_LOCK);
                    return l->isExclusive ? _Fail(ERR_IN_USE) : _NewLock(l->path,false);
        case 21: case 28: case 34: return _SetExtra(type,arg[1],arg[2],arg[3]);     // SET_PROTECT, SET_COMMENT, SET_DATE
        case 22:    return _MakeDirectory(arg[0],arg[1]);
        case 23:    return _Examine(arg[0],arg[1]);
        case 24:    return _ExamineNext(arg[0],arg[1]);
        case 25:    return _DiskInfo(arg[0]);                                       // DISK_INFO
        case 26:    return _DiskInfo(arg[1]);                                       // INFO
        case 27: case 31: return YES;                                               // FLUSH, INHIBIT
        case 29:    l = _FindLock(arg[0]);return (l == NULL) ? 0 : _Parent(l->path);
        case 40:    return _Same(arg[0],arg[1]);
        case 82:    return _Move(arg[0],arg[1],arg[2],false,isMore);                // READ
        case 87:    return _Move(arg[0],arg[1],arg[2],true,isMore);                 // WRITE
        case 1004: case 1005: case 1006: return _Open(type,arg[0],arg[1],arg[2]);   // FINDUPDATE, FINDINPUT, FINDOUTPUT
        case 1007:  return _Close(arg[0]);
        case 1008:  return _Seek(arg[0],arg[1],arg[2]);
        case 1022:  return _SetSize(arg[0],arg[1],arg[2]);
        case 1026:                                                                  // FH_FROM_LOCK, which has the lock then
            if ((l = _FindLock(arg[1])) == NULL) return _Fail(ERR_BAD_LOCK);
            strcpy(path,l->path);
            if (!_Status(path,&info)) return 0;
            if (info.isDirectory) return _Fail(ERR_WRONG_TYPE);
            {
                const int32_t handle = FSOpenMode(path,info.isProtected ? FSMODE_READ : FSMODE_READ | FSMODE_WRITE);
                if (handle < 0) return _FailStorage(handle);
                const uint32_t ok = _NewFile(arg[0],path,handle,l->isExclusive,!info.isProtected);
                if (ok != 0) _FreeLock(l);
                return ok;
            }
        case 1027:  return YES;                                                     // IS_FILESYSTEM
        case 1028:  return _ChangeMode(arg[0],arg[1],arg[2]);
        case 1030:  return ((f = _FindFile(arg[0])) == NULL) ? _Fail(ERR_BAD_LOCK) : f->isExclusive ? _Fail(ERR_IN_USE) : _NewLock(f->path,false); // COPY_DIR_FH
        case 1031:  return ((f = _FindFile(arg[0])) == NULL) ? _Fail(ERR_BAD_LOCK) : _Parent(f->path); // PARENT_FH
        case 1034:                                                                  // EXAMINE_FH
            if ((f = _FindFile(arg[0])) == NULL) return _Fail(ERR_BAD_LOCK);
            if (f->hasWritten && f->handle >= 0) FSSync(f->handle);
            strcpy(path,f->path);
            if (!_Status(path,&info)) return 0;
            info.size = f->size;
            return _FillInfo(arg[1] << 2,path,&info,0) ? YES : _Fail(ERR_NOT_FOUND);
    }
    return _Fail(ERR_UNKNOWN);
}

static bool _Packet(uint32_t a) {                                                   // A DosPacket. true : there is more of it
    uint32_t arg[5];
    bool isMore = false;
    const int type = _Read32(a + 8);
    for (int i = 0;i < 5;i++) arg[i] = _Read32(a + 20 + i * 4);
    _SetRegister(REG_FREE,0);_SetRegister(REG_USED,0);
    result2 = 0;
    const uint32_t result = _Answer(type,arg,&isMore);
    #ifdef FOLDER_LOG
    if (!isMore) LOG("Packet %d : %08X %08X %08X %08X gives %08X %d",type,(unsigned)arg[0],(unsigned)arg[1],(unsigned)arg[2],(unsigned)arg[3],(unsigned)result,(int)result2);
    #endif
    if (isMore) return true;
    moved = 0;
    _Write32(a + 12,result);_Write32(a + 16,result2);
    return false;
}

static void _Wait(int us) { _SetRegister(REG_MORE,us * (bus.isOld ? 390 : 1400) / 1000 + (us != 0)); } // (What each counts to in a millisecond)

#ifdef RUNTIME
static void _Ask(uint32_t a) {
    const bool isMore = _Packet(a);
    if (!isMore) EXTFlush();
    _Wait(isMore ? PIECE_MS * 1000 : 0);
}
static void _Hold(void) {}
static void _LetGo(void) {}
#else

//
//      The task. inHand is held while it uses anything here.
//
#define POLL_US             (100)                                                   // Ask again after this
#define QUIET_MS            (300)                                                   // Nothing for this long : write the .amiga
typedef enum { JOB_NONE,JOB_ASKED,JOB_DONE } JOB;
static volatile JOB job = JOB_NONE;
static volatile uint32_t jobPacket;
static volatile bool jobIsMore;
static TaskHandle_t worker = NULL;
static SemaphoreHandle_t inHand = NULL;

static void _Worker(void *arg) {
    while (true) {
        const bool isAsked = ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(QUIET_MS)) != 0;
        xSemaphoreTake(inHand,portMAX_DELAY);
        if (job == JOB_ASKED) { jobIsMore = _Packet(jobPacket);__sync_synchronize();job = JOB_DONE; }
        else if (!isAsked) EXTFlush();
        xSemaphoreGive(inHand);
    }
}

static void _Start(uint32_t a) { jobPacket = a;__sync_synchronize();job = JOB_ASKED;xTaskNotifyGive(worker); }

static void _Ask(uint32_t a) {
    if (job == JOB_NONE) { _Start(a);_Wait(POLL_US); }
    else if (job == JOB_DONE) {
        __sync_synchronize();
        if (jobIsMore) { _Start(a);_Wait(PIECE_MS * 1000); } else { job = JOB_NONE;_Wait(0); }
    }
}

static void _Hold(void) {                                                           // Nothing is being done, until _LetGo
    if (inHand == NULL) return;
    xSemaphoreTake(inHand,portMAX_DELAY);
    job = JOB_NONE;
}
static void _LetGo(void) { if (inHand != NULL) xSemaphoreGive(inHand); }
#endif

void FOLWrite(uint32_t a,uint32_t d) {
    switch (a & 0xFFFF) {
        case REG_PACKET:    _Ask(d);break;
        case REG_SPARE:     spare = d;break;
        case REG_VOLUME:    volume = d;port = _Read32((d << 2) + 8);break;
    }
}

// *******************************************************************************************
//
//                                          The board
//
// *******************************************************************************************

bool FOLIsWanted(void) { return isWanted; }
void FOLSetWanted(bool on) {
    isWanted = on;
    if (on && STGIsAvailable()) { FSCreateDirectory("/software"),FSCreateDirectory("/software/amiga-1200");FSCreateDirectory(FOL_DIRECTORY); }
}
bool FOLIsThere(void) { return isThere; }
uint8_t *FOLGetBoard(void) { return board; }

static void _Reset(bool on) {
    while (locks != NULL) { LOCK *l = locks;locks = l->next;_FreeListing(l->listing);free(l); }
    while (files != NULL) { OPENFILE *f = files;files = f->next;_CloseStorage(f);free(f); }
    spare = volume = port = moved = 0;
    EXTForget();
    isThere = false;
    if (!on) return;
    if (board == NULL) {
        #ifdef RUNTIME
        board = calloc(1,BOARD_SIZE);
        #else
        board = heap_caps_aligned_calloc(64,1,BOARD_SIZE,MALLOC_CAP_SPIRAM);
        #endif
    }
    if (piece == NULL) piece = malloc(PIECE);
    bool ok = board != NULL && piece != NULL;
    #ifndef RUNTIME
    if (inHand == NULL) inHand = xSemaphoreCreateMutex();
    if (ok && inHand != NULL && worker == NULL) xTaskCreatePinnedToCoreWithCaps(_Worker,"folder",8192,NULL,2,&worker,1,MALLOC_CAP_SPIRAM); // Below the drawing and sound
    ok = ok && worker != NULL;
    #endif
    if (!ok) { LOG("There isn't the memory for the directory drive");return; }
    for (uint32_t i = 0;i < folderROM_size;i++) board[(FOL_ROM_AT + i) ^ 1] = folderROM[i];
    FSOBJECTINFO info;
    const bool canBoot = FSStatus(FOL_DIRECTORY "/s/startup-sequence",&info) >= 0 || FSStatus(FOL_DIRECTORY "/System",&info) >= 0;
    _SetRegister(REG_CANBOOT,canBoot);_SetRegister(REG_MORE,0);_SetRegister(REG_FREE,0);_SetRegister(REG_USED,0);
    _SetRegister(REG_DATE,17890);_SetRegister(REG_DATE + 4,0);_SetRegister(REG_DATE + 8,0); // (Any will do)
    static const char name[] = "\5Files";
    for (int i = 0;i < (int)sizeof(name);i++) board[(REG_NAME + i) ^ 1] = name[i];
    isThere = true;
}

void FOLReset(bool on) {
    _Hold();
    _Reset(on);
    _LetGo();
}
