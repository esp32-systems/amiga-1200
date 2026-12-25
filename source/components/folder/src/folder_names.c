// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      folder_names.c
//      Purpose :   The Amiga's names on a FAT card, and what FAT can't keep.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A name is the same on the card, so that a PC sees what the Amiga does. The Amiga's are Latin 1, and the card's UTF-8.
//      What FAT doesn't allow is % and two hex digits : a \ is %5C.
//
//      Protection, comments and dates that were set are in a text file in the same directory, ".amiga". It is only there if it is
//      needed, and has a line for each file :
//
//      It is written when nothing has been asked for a moment, as copying a directory changes it several times for each file.
//
//          <name on the card> <tab> <protection in hex> <tab> <days>,<minutes>,<fiftieths>, or - <tab> <comment>
//

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "folder_local.h"

#define EXTRA_NAME          ".amiga"
#define EXTRA_MOST          (0x40000)                                               // The longest of those that is read

static bool _IsHex(char c) { return strchr("0123456789ABCDEF",c) != NULL && c != '\0'; }
static int _Hex(char c) { return (c <= '9') ? c - '0' : c - 'A' + 10; }
static bool _IsAwkward(int c,bool isFirst,bool isLast) {
    return c < 32 || c == 127 || strchr("\\:*?\"<>|%",c) != NULL || (isLast && (c == '.' || c == ' ')) || (isFirst && c == ' ');
}

bool NAMToStorage(const char *name,char *out,int size) {
    const uint8_t *p = (const uint8_t *)name;
    char *o = out;
    if (*p == '\0' || strlen(name) >= NAME_SIZE) return false;
    for (int i = 0;p[i] != '\0';i++) {
        if (o - out > size - 5) return false;
        if (p[i] >= 0x80) { *o++ = 0xC0 | (p[i] >> 6);*o++ = 0x80 | (p[i] & 0x3F); }
        else if ((p[i] != '%' && _IsAwkward(p[i],i == 0,p[i + 1] == '\0')) || (p[i] == '%' && _IsHex(p[i + 1]) && _IsHex(p[i + 2]))) o += sprintf(o,"%%%02X",p[i]);
        else *o++ = p[i];
    }
    *o = '\0';
    if (o - out > FS_MAXFILENAMESIZE) return false;
    if (strcasecmp(out,EXTRA_NAME) == 0) return false;
    return true;
}

bool NAMToAmiga(const char *name,char *out) {
    int n = 0;
    if (strcasecmp(name,EXTRA_NAME) == 0 || strcmp(name,".") == 0 || strcmp(name,"..") == 0) return false;
    for (const uint8_t *p = (const uint8_t *)name;*p != '\0';p++) {
        int c = *p;
        if ((c & 0xFC) == 0xC0 && (p[1] & 0xC0) == 0x80) { c = ((c & 3) << 6) | (p[1] & 0x3F);p++;if (c < 0x80) return false; }
        else if (c >= 0x80) return false;                                           // Not in Latin 1
        else if (c == '%' && _IsHex(p[1]) && _IsHex(p[2])) { c = _Hex(p[1]) * 16 + _Hex(p[2]);p += 2;if (c == 0 || c == '/' || c == ':') return false; }
        else if (c == ':') return false;
        if (n >= NAME_SIZE - 1) return false;
        out[n++] = c;
    }
    out[n] = '\0';
    return n != 0;
}

// *******************************************************************************************
//
//                                  What FAT can't keep
//
// *******************************************************************************************

//
//      One directory's text is kept, as a listing asks for all of it.
//
static char *text = NULL,textOf[PATH_SIZE] = "";
static bool isKept = false,isChanged = false;

void EXTFlush(void) {
    char file[PATH_SIZE + 8];
    if (!isChanged) return;
    isChanged = false;
    snprintf(file,sizeof(file),"%s/" EXTRA_NAME,textOf);
    if (text == NULL || text[0] == '\0') { FSRemove(file);return; }
    const int32_t handle = FSOpenMode(file,FSMODE_WRITE | FSMODE_CREATE);
    if (handle < 0) { LOG("Can't write %s",file);return; }
    const int32_t size = strlen(text);
    if (FSWrite(handle,text,size) != size) LOG("Can't write all of %s",file);
    FSClose(handle);
}

void EXTForget(void) { EXTFlush();free(text);text = NULL;isKept = false; }

static const char *_Split(const char *path,char *directory) {                       // The name, and where it is
    const char *slash = strrchr(path,'/');
    memcpy(directory,path,slash - path);directory[slash - path] = '\0';
    return slash + 1;
}

static void _Load(const char *directory) {
    if (isKept && strcasecmp(directory,textOf) == 0) return;
    EXTForget();
    char name[PATH_SIZE + 8];
    strcpy(textOf,directory);isKept = true;
    snprintf(name,sizeof(name),"%s/" EXTRA_NAME,directory);
    const int32_t file = FSOpenMode(name,FSMODE_READ);
    if (file < 0) return;
    const int32_t size = FSSize(file);
    if (size > 0 && size < EXTRA_MOST && (text = malloc(size + 1)) != NULL) {
        const int32_t done = FSRead(file,text,size);
        text[(done < 0) ? 0 : done] = '\0';
    }
    FSClose(file);
}

static char *_Find(const char *name) {                                              // Its line
    const size_t length = strlen(name);
    for (char *p = text;p != NULL && *p != '\0';) {
        if (strncasecmp(p,name,length) == 0 && p[length] == '\t') return p;
        p = strchr(p,'\n');if (p != NULL) p++;
    }
    return NULL;
}

void EXTGet(const char *path,EXTRA *extra) {
    char directory[PATH_SIZE];
    memset(extra,0,sizeof(EXTRA));
    const char *name = _Split(path,directory);
    _Load(directory);
    const char *p = _Find(name);
    if (p == NULL) return;
    p += strlen(name) + 1;
    extra->bits = strtoul(p,(char **)&p,16);
    if (*p == '\t') p++;
    int days,minutes,ticks;
    if (sscanf(p,"%d,%d,%d",&days,&minutes,&ticks) == 3) { extra->hasDate = true;extra->date[0] = days;extra->date[1] = minutes;extra->date[2] = ticks; }
    while (*p != '\t' && *p != '\n' && *p != '\0') p++;
    if (*p == '\t') for (int i = 0;i < COMMENT_SIZE - 1 && p[i + 1] != '\n' && p[i + 1] != '\r' && p[i + 1] != '\0';i++) extra->comment[i] = p[i + 1];
}

bool EXTSet(const char *path,const EXTRA *extra) {
    char directory[PATH_SIZE],line[FS_MAXFILENAMESIZE + COMMENT_SIZE + 80] = "";
    const char *name = _Split(path,directory);
    _Load(directory);
    if (extra != NULL && (extra->bits != 0 || extra->hasDate || extra->comment[0] != '\0')) {
        int n = snprintf(line,sizeof(line),"%s\t%X\t",name,(unsigned)extra->bits);
        if (extra->hasDate) n += snprintf(line + n,sizeof(line) - n,"%d,%d,%d\t",(int)extra->date[0],(int)extra->date[1],(int)extra->date[2]);
        else n += snprintf(line + n,sizeof(line) - n,"-\t");
        for (const char *p = extra->comment;*p != '\0' && n < (int)sizeof(line) - 2;p++) line[n++] = (*p == '\n' || *p == '\r') ? ' ' : *p;
        line[n++] = '\n';line[n] = '\0';
    }
    char *was = _Find(name);
    if (was == NULL && line[0] == '\0') return true;
    const size_t before = (text == NULL) ? 0 : (was != NULL) ? (size_t)(was - text) : strlen(text);
    const char *after = "";
    if (was != NULL) { after = strchr(was,'\n');after = (after == NULL) ? "" : after + 1; }
    char *now = malloc(before + strlen(line) + strlen(after) + 2);
    if (now == NULL) return false;
    if (before != 0) memcpy(now,text,before);
    size_t at = before;
    if (at != 0 && now[at - 1] != '\n') now[at++] = '\n';
    strcpy(now + at,line);strcat(now + at,after);
    free(text);text = now;isChanged = true;
    return true;
}
