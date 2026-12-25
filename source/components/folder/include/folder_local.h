// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      folder_local.h
//      Purpose :   Names, and what FAT can't keep (folder_names.c), for folder.c.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "folder_module.h"
#include "storage_module.h"

#define NAME_SIZE           (108)                                                   // An Amiga's name, and a 0
#define PATH_SIZE           (400)                                                   // One on the storage
#define COMMENT_SIZE        (80)

typedef struct {
    uint32_t bits;                                                                  // Protection : as the Amiga has them
    bool hasDate;
    int32_t date[3];                                                                // Days since 1978, minutes, fiftieths
    char comment[COMMENT_SIZE];
} EXTRA;

bool NAMToStorage(const char *name,char *out,int size);                             // An Amiga's name, as it is on the storage. false : it can't be
bool NAMToAmiga(const char *name,char *out);                                        // and back. false : the Amiga is not to see it
void EXTGet(const char *path,EXTRA *extra);                                         // What is known of a file, or the usual
bool EXTSet(const char *path,const EXTRA *extra);                                   // NULL : nothing any more
void EXTFlush(void);                                                                // Write what was changed
void EXTForget(void);                                                               // Read it again
