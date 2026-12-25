// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hardfile.c
//      Purpose :   Hard drives, as files on the storage.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are two kinds of HDF. One is all of a drive, and one of its first 16 blocks begins "RDSK", which lists the
//      partitions. The other is only what is in a partition. That is given a cylinder in front of it, made up here, with a
//      RDSK block and a PART block. The Amiga can't write to those.
//
//      A partition has 1 head and 32 sectors a track, as other emulators have it. The file system finds its root block from the
//      partition's size, so this must be the same. What is left over at its end isn't used.
//

#include "gayle_module.h"
#include "storage_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define BUFFER_SECTORS      (64)
#define PART_SECTORS        (32)                                                    // A track of a partition
#define SAVE_FRAMES         (50)

HARDFILE hardFiles[HDF_DRIVES];

static uint32_t _Long(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static void _SetLong(uint8_t *p,int n,uint32_t v) { p += n * 4;p[0] = v >> 24;p[1] = v >> 16;p[2] = v >> 8;p[3] = v; }

const char *HDFWhere(int drive) { return hardFiles[drive].isThere ? hardFiles[drive].name : ""; }

static bool _ReadFile(HARDFILE *h,uint32_t sector,uint8_t *data,uint32_t count) {
    const int32_t size = count * HDF_SECTOR;
    return FSSeek(h->file,sector * HDF_SECTOR) >= 0 && FSRead(h->file,data,size) == size;
}

/**
 * @brief      The numbers in a block add up to 0.
 */
static void _AddCheck(uint8_t *data) {
    uint32_t sum = 0;
    for (int i = 0;i < 64;i++) sum += _Long(data + i * 4);
    _SetLong(data,2,_Long(data + 8) - sum);
}

/**
 * @brief      One of the sectors in front of a partition.
 */
static void _MakeSector(HARDFILE *h,uint32_t sector,uint8_t *data) {
    memset(data,0,HDF_SECTOR);
    if (sector > 1) return;
    memcpy(data,(sector == 0) ? "RDSK" : "PART",4);
    _SetLong(data,1,64);_SetLong(data,3,7);
    if (sector == 0) {
        _SetLong(data,4,HDF_SECTOR);_SetLong(data,5,0x12);                          // (No more drives' numbers after it)
        for (int i = 6;i < 16;i++) _SetLong(data,i,0xFFFFFFFF);
        _SetLong(data,7,1);                                                         // Where the partition's is
        _SetLong(data,16,h->cylinders);_SetLong(data,17,h->sectors);_SetLong(data,18,h->heads);
        _SetLong(data,19,1);_SetLong(data,20,h->cylinders);
        _SetLong(data,24,h->cylinders);_SetLong(data,25,h->cylinders);_SetLong(data,26,3);
        _SetLong(data,33,PART_SECTORS - 1);_SetLong(data,34,1);_SetLong(data,35,h->cylinders - 1);
        _SetLong(data,36,PART_SECTORS);_SetLong(data,38,1);
        memcpy(data + 160,"AMIGA   HARD FILE       1.0 ",28);
    } else {
        uint8_t first[HDF_SECTOR];
        const int drive = h - hardFiles;
        _SetLong(data,4,0xFFFFFFFF);_SetLong(data,5,1);                             // The last one, and it can be started from
        memcpy(data + 36,"\3DH0",4);data[39] += drive;
        _SetLong(data,32,16);_SetLong(data,33,HDF_SECTOR / 4);
        _SetLong(data,35,1);_SetLong(data,36,1);_SetLong(data,37,PART_SECTORS);     // Heads, sectors in a block, and a track
        _SetLong(data,38,2);                                                        // Kept for starting from
        _SetLong(data,41,1);_SetLong(data,42,h->cylinders - 1);
        _SetLong(data,43,30);_SetLong(data,45,0x1FE00);_SetLong(data,46,0x7FFFFFFE);
        _SetLong(data,48,0x444F5303);                                               // The fast file system, unless it says
        if (_ReadFile(h,0,first,1) && first[0] >= 'A' && first[0] <= 'Z') _SetLong(data,48,_Long(first));
    }
    _AddCheck(data);
}

/**
 * @brief      What a whole drive's RDSK block says it has.
 */
static bool _FindDrive(HARDFILE *h) {
    uint8_t data[HDF_SECTOR];
    for (uint32_t i = 0;i < 16 && i < h->inFile;i++) {
        if (!_ReadFile(h,i,data,1)) return false;
        if (memcmp(data,"RDSK",4) != 0) continue;
        h->cylinders = _Long(data + 64);h->sectors = _Long(data + 68);h->heads = _Long(data + 72);
        if (h->sectors == 0 || h->sectors > 255 || h->heads == 0 || h->heads > 16 || h->cylinders == 0 || h->cylinders > 65535) {
            h->heads = 16;h->sectors = 63;                                          // More than an IDE drive can say
            h->cylinders = (h->inFile + 16 * 63 - 1) / (16 * 63);
        }
        return true;
    }
    return false;
}

bool HDFInsert(int drive,const char *name) {
    HARDFILE *h = &hardFiles[drive];
    if (h->isThere) { HDFSync(h);FSClose(h->file); }
    h->isThere = false;h->bufferCount = 0;h->unsaved = 0;
    if (name == NULL || name[0] == '\0') return true;
    if (strlen(name) >= sizeof(h->name) || !STGIsAvailable()) return false;
    for (int i = 0;i < HDF_DRIVES;i++) if (strcasecmp(HDFWhere(i),name) == 0) return false; // Not the same one twice
    strcpy(h->name,name);
    h->isProtected = false;
    h->file = FSOpenMode(h->name,FSMODE_READ | FSMODE_WRITE);
    if (h->file < 0) { h->file = FSOpenMode(h->name,FSMODE_READ);h->isProtected = true; }
    if (h->file < 0) return false;
    FSFastSeek(h->file);
    if (h->buffer == NULL) {
        #ifdef RUNTIME
        h->buffer = malloc(BUFFER_SECTORS * HDF_SECTOR);
        #else
        h->buffer = heap_caps_aligned_alloc(64,BUFFER_SECTORS * HDF_SECTOR,MALLOC_CAP_SPIRAM);
        #endif
    }
    h->inFile = (uint32_t)FSSize(h->file) / HDF_SECTOR;
    if (h->buffer == NULL || h->inFile < PART_SECTORS * 4) { FSClose(h->file);return false; }
    h->inFront = 0;
    if (!_FindDrive(h)) {
        h->inFront = PART_SECTORS;h->heads = 1;h->sectors = PART_SECTORS;
        h->cylinders = h->inFile / PART_SECTORS + 1;
        if (h->cylinders > 65535) h->cylinders = 65535;
    }
    h->total = h->cylinders * h->heads * h->sectors;
    h->isThere = true;
    LOG("%s : %s, %d cylinders, %d heads, %d sectors%s",name,h->inFront ? "a partition" : "a drive",(int)h->cylinders,(int)h->heads,(int)h->sectors,h->isProtected ? ", read only" : "");
    return true;
}

/**
 * @brief      Make an empty one. It is a partition, which Workbench can format.
 */
bool HDFCreate(const char *name,int megabytes) {
    char copy[132];
    uint8_t *zero = calloc(1,32768);
    if (zero == NULL || strlen(name) >= sizeof(copy)) { free(zero);return false; }
    strcpy(copy,name);
    int32_t file = FSOpenMode(copy,FSMODE_WRITE | FSMODE_NEW);                      // (Never over one that is there)
    bool ok = file >= 0;
    for (int i = 0;ok && i < megabytes * 32;i++) ok = FSWrite(file,zero,32768) == 32768;
    if (file >= 0 && FSClose(file) < 0) ok = false;
    if (file >= 0 && !ok) FSDelete(copy);
    free(zero);
    return ok;
}

bool HDFRead(HARDFILE *h,uint32_t sector,uint8_t *data) {
    if (sector >= h->total) return false;
    if (sector < h->inFront) { _MakeSector(h,sector,data);return true; }
    sector -= h->inFront;
    if (sector >= h->inFile) { memset(data,0,HDF_SECTOR);return true; }
    if (sector < h->bufferAt || sector >= h->bufferAt + h->bufferCount) {           // It and those after it
        const uint32_t left = h->inFile - sector,count = (left < BUFFER_SECTORS) ? left : BUFFER_SECTORS;
        h->bufferCount = 0;
        if (!_ReadFile(h,sector,h->buffer,count)) return false;
        h->bufferAt = sector;h->bufferCount = count;
    }
    memcpy(data,h->buffer + (sector - h->bufferAt) * HDF_SECTOR,HDF_SECTOR);
    return true;
}

bool HDFWrite(HARDFILE *h,uint32_t sector,const uint8_t *data,uint32_t count) {
    if (h->isProtected || sector >= h->total || count > h->total - sector) return false;
    while (count > 0 && sector < h->inFront) { sector++;data += HDF_SECTOR;count--; } // (Those aren't kept)
    if (count == 0) return true;
    sector -= h->inFront;
    if (sector >= h->inFile || count > h->inFile - sector) return false;
    if (sector < h->bufferAt + h->bufferCount && sector + count > h->bufferAt) h->bufferCount = 0;
    h->unsaved = SAVE_FRAMES;
    const int32_t size = count * HDF_SECTOR;
    return FSSeek(h->file,sector * HDF_SECTOR) >= 0 && FSWrite(h->file,(void *)data,size) == size;
}

void HDFSync(HARDFILE *h) { if (h->isThere && h->unsaved != 0) { h->unsaved = 0;FSSync(h->file); } }
