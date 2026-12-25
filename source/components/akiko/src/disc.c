// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disc.c
//      Purpose :   A CD, as files on the storage.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      An ISO is one track of data, 2048 bytes a sector. A CUE is a text file that says what is in one BIN file, or one for each
//      track. What the drive is given are whole sectors, of 2352 bytes, whatever is in the file.
//
//      Sectors are read ahead of the drive. On the board that is done by a task on core 1, so the Amiga never waits for the card.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "akiko_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#endif

#define AHEAD               (32)                                                    // Sectors, a power of 2
#define AT_ONCE             (8)
#define WAV_HEADER          (44)                                                    // What is before the music in a WAV

CDDISC cdDisc;
static char where[FS_MAXFILENAMESIZE + 1] = "";
static char *files[CD_TRACKS];
static int fileCount = 0,openFile = -1;
static int32_t handle = -1;

static uint8_t *buffer = NULL;
static volatile uint32_t in = 0,out = 0;                                            // Sectors put in, and taken
static volatile int nextSector = 0,step = 1;
static volatile bool isReading = false;

// *******************************************************************************************
//
//                                      What is on it
//
// *******************************************************************************************

static void _Close(void) { if (handle >= 0) FSClose(handle);handle = -1;openFile = -1; }

static bool _Open(int file) {
    if (file == openFile) return true;
    _Close();
    handle = FSOpenMode(files[file],FSMODE_READ);
    if (handle < 0) return false;
    openFile = file;
    return true;
}

static void _Forget(void) {
    _Close();
    for (int i = 0;i < fileCount;i++) free(files[i]);
    fileCount = 0;
    memset(&cdDisc,0,sizeof(cdDisc));
}

static int _AddFile(const char *cue,const char *name) {                             // Beside the CUE
    char path[FS_MAXFILENAMESIZE * 2 + 2];
    const char *slash = strrchr(cue,'/'),*own = strrchr(name,'/'),*other = strrchr(name,'\\');
    if (own != NULL) name = own + 1;
    if (other != NULL && other > name) name = other + 1;
    snprintf(path,sizeof(path),"%.*s/%s",(slash == NULL) ? 0 : (int)(slash - cue),cue,name);
    if (fileCount == CD_TRACKS) return -1;
    files[fileCount] = strdup(path);
    return fileCount++;
}

static int _Sectors(int file,int size) {                                            // How many there are in it
    return (_Open(file) && size != 0) ? FSSize(handle) / size : 0;
}

static bool _ReadCue(const char *name) {
    const int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    char *text = (size > 0 && size < 0x10000) ? malloc(size + 1) : NULL;
    const bool ok = text != NULL && FSRead(h,text,size) == size;
    FSClose(h);
    if (!ok) { free(text);return false; }
    text[size] = '\0';
    int file = -1,before = 0,first = -1,gaps = 0,index0 = -1,header = 0;             // before : sectors in the files before this one
    CDTRACK *t = NULL;
    char *next;
    for (char *p = text;p != NULL && *p != '\0';p = next) {
        next = strpbrk(p,"\r\n");if (next != NULL) *next++ = '\0';
        while (*p == ' ' || *p == '\t' || (uint8_t)*p >= 0x80) p++;                 // (And what some editors put first)
        char word[16];
        int n,m,s,f;
        if (strncasecmp(p,"FILE",4) == 0) {
            if (t != NULL && file >= 0) before += _Sectors(file,t->size);
            char *from = strchr(p,'"'),*to = (from == NULL) ? NULL : strchr(from + 1,'"');
            if (from == NULL) { from = p + 4;to = strrchr(p,' '); }
            if (to == NULL || to <= from) break;
            header = (strstr(to + 1,"WAVE") != NULL) ? WAV_HEADER : 0;
            *to = '\0';from++;while (*from == ' ') from++;
            file = _AddFile(name,from);first = cdDisc.tracks;
            if (file < 0 || !_Open(file)) { LOG("%s isn't there",(file < 0) ? from : files[file]);free(text);return false; }
        } else if (sscanf(p,"TRACK %d %15s",&n,word) == 2 && file >= 0 && cdDisc.tracks < CD_TRACKS) {
            t = &cdDisc.track[cdDisc.tracks++];
            t->number = n;t->file = file;t->isAudio = strcasecmp(word,"AUDIO") == 0;
            const char *slash = strchr(word,'/');
            t->size = (slash == NULL) ? CD_SECTOR : atoi(slash + 1);
            t->offset = (t->size == CD_SECTOR) ? 0 : 16;
            if (strncasecmp(word,"MODE2",5) == 0 && t->size == 2048) t->offset = 24;
            index0 = -1;
        } else if (sscanf(p,"PREGAP %d:%d:%d",&m,&s,&f) == 3 && t != NULL) gaps += (m * 60 + s) * 75 + f; // Not in the file
        else if (sscanf(p,"INDEX %d %d:%d:%d",&n,&m,&s,&f) == 4 && t != NULL) {
            const int at = (m * 60 + s) * 75 + f;
            if (n == 0) index0 = at;
            if (n == 1) {
                t->start = before + gaps + at;t->pregap = (index0 < 0) ? 0 : at - index0;
                t->inFile = header + at * t->size;
                if (cdDisc.tracks - 1 > first && t[-1].size != t->size) t->inFile = t[-1].inFile + (t->start - t[-1].start) * t[-1].size; // Two sizes in one file
            }
        }
    }
    free(text);
    if (t == NULL) return false;
    cdDisc.sectors = t->start + (FSSize(handle) - t->inFile) / t->size;
    return cdDisc.sectors > 0;
}

int CDFind(int sector) {
    int i = cdDisc.tracks - 1;
    while (i > 0 && sector < cdDisc.track[i].start - cdDisc.track[i].pregap) i--;
    return i;
}

static uint8_t _BCD(int n) { return n / 10 * 16 + n % 10; }

/**
 * @brief      Some whole sectors, one after the other. What can't be read is 0.
 */
static void _ReadSectors(int sector,int count,uint8_t *to) {
    static uint8_t *raw = NULL;
    if (raw == NULL) raw = malloc(AT_ONCE * CD_SECTOR);
    while (count > 0) {
        int n = (count > AT_ONCE) ? AT_ONCE : count;
        memset(to,0,n * CD_SECTOR);
        if (cdDisc.tracks != 0 && sector >= 0 && sector < cdDisc.sectors && raw != NULL) {
            const int i = CDFind(sector);
            const CDTRACK *t = &cdDisc.track[i];
            const int end = (i + 1 < cdDisc.tracks) ? t[1].start - t[1].pregap : cdDisc.sectors;
            if (n > end - sector) n = end - sector;
            const int64_t at = t->inFile + (int64_t)(sector - t->start) * t->size;
            if (at >= 0 && _Open(t->file) && FSSeek(handle,at) >= 0) {
                const int32_t got = FSRead(handle,raw,n * t->size);
                for (int k = 0;k < n && (k + 1) * t->size <= got;k++) memcpy(to + k * CD_SECTOR + t->offset,raw + k * t->size,t->size);
            }
            if (!t->isAudio) for (int k = 0;k < n;k++) {                            // Its beginning, if the file has none
                uint8_t *p = to + k * CD_SECTOR;
                const int absolute = sector + k + CD_LEAD_IN;
                if (t->offset != 0) {
                    memset(p,0xFF,12);p[0] = p[11] = 0;
                    p[12] = _BCD(absolute / 4500);p[13] = _BCD(absolute / 75 % 60);p[14] = _BCD(absolute % 75);p[15] = (t->offset == 24 || t->size == 2336) ? 2 : 1;
                }
            }
        }
        sector += n;count -= n;to += n * CD_SECTOR;
    }
}

// *******************************************************************************************
//
//                                      Reading ahead
//
// *******************************************************************************************

static bool _Fill(void) {                                                           // Some more. false : there is enough
    if (!isReading || in - out > AHEAD - AT_ONCE) return false;
    int n = (step == 1) ? AT_ONCE - (in % AT_ONCE) : 1;
    _ReadSectors(nextSector,n,buffer + (in % AHEAD) * CD_SECTOR);
    nextSector += (step == 1) ? n : step;
    __sync_synchronize();in += n;
    return true;
}

#ifdef RUNTIME
static void _Hold(void) {}
static void _LetGo(void) {}
static bool _Prepare(void) { return true; }
static void _Wake(void) {}
#else
static TaskHandle_t reader = NULL;
static SemaphoreHandle_t inHand = NULL;
static void _Reader(void *arg) {
    while (true) {
        ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(500));
        bool isMore = true;
        while (isMore) { xSemaphoreTake(inHand,portMAX_DELAY);isMore = _Fill();xSemaphoreGive(inHand); }
    }
}
static void _Hold(void) { if (inHand != NULL) xSemaphoreTake(inHand,portMAX_DELAY); }
static void _LetGo(void) { if (inHand != NULL) xSemaphoreGive(inHand); }
static bool _Prepare(void) {
    if (inHand == NULL) inHand = xSemaphoreCreateMutex();
    if (inHand != NULL && reader == NULL) xTaskCreatePinnedToCoreWithCaps(_Reader,"cd",6144,NULL,2,&reader,1,MALLOC_CAP_SPIRAM); // Below the drawing and sound
    return reader != NULL;
}
static void _Wake(void) { if (reader != NULL) xTaskNotifyGive(reader); }
#endif

void CDStart(int sector,int by) {
    if (buffer == NULL) buffer = malloc(AHEAD * CD_SECTOR);
    if (buffer == NULL || !_Prepare()) { LOG("There isn't the memory for the CD");return; }
    _Hold();
    in = out = 0;nextSector = sector;step = by;isReading = true;
    _LetGo();
    _Wake();
}

void CDStop(void) { _Hold();isReading = false;in = out = 0;_LetGo(); }

const uint8_t *CDNext(void) {
    #ifdef RUNTIME
    if (in == out) _Fill();
    #endif
    if (in == out) { _Wake();return NULL; }
    __sync_synchronize();
    return buffer + (out % AHEAD) * CD_SECTOR;
}

void CDTaken(void) { out++;if (in - out <= AHEAD / 2) _Wake(); }

/**
 * @brief      Put one in the drive, in place of any there.
 */
bool CDInsert(const char *name) {
    CDStop();
    _Hold();
    _Forget();where[0] = '\0';
    bool ok = true;
    if (name != NULL && name[0] != '\0') {
        const char *type = strrchr(name,'.');
        if (type != NULL && strcasecmp(type,".cue") == 0) ok = _ReadCue(name);
        else {
            files[fileCount++] = strdup(name);
            CDTRACK *t = &cdDisc.track[0];
            uint8_t start[16];
            ok = _Open(0) && FSRead(handle,start,16) == 16;
            const bool isWhole = ok && start[0] == 0 && start[1] == 0xFF && start[10] == 0xFF && start[11] == 0; // A BIN on its own
            t->number = 1;t->size = isWhole ? CD_SECTOR : 2048;t->offset = isWhole ? 0 : 16;
            cdDisc.tracks = 1;cdDisc.sectors = _Sectors(0,t->size);
            ok = ok && cdDisc.sectors > 16;
        }
        if (ok) { snprintf(where,sizeof(where),"%s",name);LOG("CD : %s, %d tracks, %d sectors",name,cdDisc.tracks,cdDisc.sectors); }
        else _Forget();
    }
    _LetGo();
    DRVChanged();
    return ok;
}

const char *CDWhere(void) { return where; }
