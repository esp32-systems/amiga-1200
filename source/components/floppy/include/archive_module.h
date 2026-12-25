// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      archive_module.h
//      Purpose :   Files in ZIPs, and packed with gzip (ADZ).
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

int ARCInflate(const uint8_t *in,uint32_t inSize,uint8_t *out,uint32_t outSize);    // Bytes made, or -1 if it is damaged
uint8_t *ARCUnzip(const uint8_t *gz,uint32_t size,uint32_t *outSize);               // A gzip file's, malloced. NULL if it can't be
//
//      The nth file in a ZIP that wanted() likes, from 0. The name is its whole one. false : there is no such one.
//
typedef struct { char name[128];uint32_t size,packed,offset;int method; } ARCENTRY;
bool ARCFind(const uint8_t *zip,uint32_t size,int n,bool (*wanted)(const char *name,uint32_t size),ARCENTRY *entry);
uint8_t *ARCExtract(const uint8_t *zip,uint32_t size,const ARCENTRY *entry);        // Malloced
