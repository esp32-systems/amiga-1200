// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      files.c
//      Purpose :   Disks from files : ADF, ADZ, and in ZIPs. Saving them.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "floppy_module.h"
#include "archive_module.h"
#include "storage_module.h"

#define SAVES               "/software/amiga-1200/saves"

static bool _Ends(const char *name,const char *with) {
    const int n = strlen(name),w = strlen(with);
    return n >= w && strcasecmp(name + n - w,with) == 0;
}

static bool _IsDisk(const char *name,uint32_t size) {
    return strstr(name,"__MACOSX") == NULL && (_Ends(name,".adf") || _Ends(name,".adz") || _Ends(name,".adf.gz"));
}

/**
 * @brief      All of a file. NULL if it can't be read. (Its name can't have been changed, but the storage part wants it so.)
 */
static uint8_t *_ReadAll(const char *name,uint32_t *size) {
    const int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    if (h < 0) return NULL;
    const int32_t n = FSSize(h);
    uint8_t *data = (n > 0 && n < 0x2000000) ? malloc(n) : NULL;
    if (data != NULL && FSRead(h,data,n) != n) { free(data);data = NULL; }
    FSClose(h);
    *size = n;
    return data;
}

/**
 * @brief      The nth disk in a ZIP, by name, as they can be in any order in it. Numbers go by their value, so 10 is after 9.
 */
static int _Compare(const void *a,const void *b) {
    const char *p = ((const ARCENTRY *)a)->name,*q = ((const ARCENTRY *)b)->name;
    while (*p != '\0' && *q != '\0') {
        if (*p >= '0' && *p <= '9' && *q >= '0' && *q <= '9') {
            const long m = strtol(p,(char **)&p,10),n = strtol(q,(char **)&q,10);
            if (m != n) return (m < n) ? -1 : 1;
            continue;
        }
        const int d = (*p | 0x20) - (*q | 0x20);
        if (d != 0) return d;
        p++;q++;
    }
    return (int)(uint8_t)*p - (int)(uint8_t)*q;
}

#define MAX_DISKS           (32)
static bool _FindDisk(const uint8_t *zip,uint32_t size,int which,ARCENTRY *e) {
    ARCENTRY *all = malloc(sizeof(ARCENTRY) * MAX_DISKS);
    int n = 0;
    if (all == NULL) return false;
    while (n < MAX_DISKS && ARCFind(zip,size,n,_IsDisk,&all[n])) n++;
    qsort(all,n,sizeof(ARCENTRY),_Compare);
    if (which < n) *e = all[which];
    free(all);
    return which < n;
}

/**
 * @brief      The name without which disk it is, and that : "x.zip#2" is x.zip, and 1.
 */
static int _Split(const char *name,char *file) {
    snprintf(file,FLP_NAME,"%s",name);
    char *hash = strrchr(file,'#');
    if (hash == NULL || hash[1] < '1' || hash[1] > '9' || strspn(hash + 1,"0123456789") != strlen(hash + 1)) return 0;
    *hash = '\0';
    return atoi(hash + 1) - 1;
}

/**
 * @brief      Where a packed disk is saved, if it is written to.
 */
static void _SaveName(const char *name,char *save) {
    char file[FLP_NAME];
    const int n = _Split(name,file);
    const char *base = strrchr(file,'/');
    base = (base == NULL) ? file : base + 1;
    int length = strlen(base) - 4;                                                  // Without its .zip
    if (length < 1) length = 1;
    if (length > 80) length = 80;
    sprintf(save,"%s/%.*s-%d.adf",SAVES,length,base,n + 1);
}

int FLPCountDisks(const char *name) {
    char file[FLP_NAME];
    _Split(name,file);
    if (!_Ends(file,".zip")) return _IsDisk(file,0) ? 1 : 0;
    uint32_t size;
    uint8_t *zip = _ReadAll(file,&size);
    if (zip == NULL) return 0;
    ARCENTRY e;
    int n = 0;
    while (ARCFind(zip,size,n,_IsDisk,&e)) n++;
    free(zip);
    return n;
}

bool FLPInsert(int drive,const char *name) {
    if (name == NULL || name[0] == '\0') return FLPInsertData(drive,NULL,0,NULL);
    char file[FLP_NAME],save[FLP_NAME];
    _Split(name,file);
    uint32_t size;
    uint8_t *data = NULL;
    const bool isPacked = !_Ends(file,".adf");
    if (isPacked) {                                                                 // One of ours, if it has been written to
        _SaveName(name,save);
        data = _ReadAll(save,&size);
        if (data != NULL) return FLPInsertData(drive,data,size,name);
    }
    data = _ReadAll(file,&size);
    return data != NULL && FLPInsertPacked(drive,data,size,name);
}

bool FLPInsertPacked(int drive,uint8_t *data,uint32_t size,const char *name) {
    char file[FLP_NAME];
    const int which = _Split(name,file);
    if (size > 4 && memcmp(data,"PK\3\4",4) == 0) {
        ARCENTRY e;
        uint8_t *disk = _FindDisk(data,size,which,&e) ? ARCExtract(data,size,&e) : NULL;
        free(data);
        if (disk == NULL) return false;
        data = disk;size = e.size;
    }
    if (size > 2 && data[0] == 0x1F && data[1] == 0x8B) {
        uint32_t newSize;
        uint8_t *disk = ARCUnzip(data,size,&newSize);
        free(data);
        if (disk == NULL) return false;
        data = disk;size = newSize;
    }
    return FLPInsertData(drive,data,size,name);
}

bool FLPNextDisk(int drive) {
    char file[FLP_NAME],next[FLP_NAME + 16];
    const int n = _Split(FLPWhere(drive),file),count = FLPCountDisks(file);
    if (count > 1) {
        snprintf(next,sizeof(next),"%s#%d",file,(n + 1) % count + 1);
        return FLPInsert(drive,next);
    }
    char *digit = NULL;                                                             // Files of their own : the one after "disk", or the
    for (char *p = strrchr(file,'/');p != NULL && *p != '\0';p++) {                 // last one before its type
        if (strncasecmp(p,"disk",4) == 0 || strncasecmp(p,"disc",4) == 0) {
            char *q = p + 4;
            while (*q == ' ' || *q == '_' || *q == '-' || *q == '.') q++;
            if (*q >= '0' && *q <= '9') { digit = q;break; }
        }
        if (*p >= '0' && *p <= '9' && strchr(p,'.') != NULL) digit = p;
    }
    if (digit == NULL) return false;
    const char was = *digit;
    FSOBJECTINFO info;
    for (int i = 1;i < 10;i++) {                                                    // The next there is, or the first again
        const char c = '0' + (was - '0' + i) % 10;
        *digit = c;
        if (c != was && FSStatus(file,&info) == 0 && FLPInsert(drive,file)) return true;
    }
    return false;
}

/**
 * @brief      A disk has been written to : save all of it. Those that didn't come from the storage aren't.
 */
void FLPSave(int n,const char *name,const uint8_t *data,uint32_t size) {
    char save[FLP_NAME];
    if (name[0] != '/') return;
    if (_Ends(name,".adf")) snprintf(save,sizeof(save),"%.*s",FLP_NAME - 1,name);
    else { FSCreateDirectory("/software"),FSCreateDirectory("/software/amiga-1200");FSCreateDirectory(SAVES);_SaveName(name,save); }
    const int32_t h = FSOpenMode(save,FSMODE_READ | FSMODE_WRITE | FSMODE_CREATE);
    const bool isDone = h >= 0 && FSWrite(h,(void *)data,size) == (int32_t)size;
    if (h >= 0) FSClose(h);
    LOG(isDone ? "DF%d is saved : %s" : "DF%d can't be saved : %s",n,save);
}
