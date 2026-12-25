// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.h
//      Purpose :   The menu and the settings.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include <stdint.h>
#include <stdbool.h>

bool MENKey(uint8_t code);                                                          // One has gone down : true if it is the menu's
bool MENUpdate(void);                                                               // Call it all the time : true if it is open
void SETLoad(void);                                                                 // Before the command line's options
bool SETSave(void);
void SETReadDisplay(void);                                                          // The board's display, 50Hz or 60Hz
int SETGetDisplay(void);
bool SETIsTrying(void);
void SETKeepDisplay(void);
bool SETTryDisplay(void);
bool APPChangeModel(int model);                                                     // main.c : 1200 or 500, now. false : it has no ROM
int SETGetVolume(void);
void SETSetVolume(int percent);
