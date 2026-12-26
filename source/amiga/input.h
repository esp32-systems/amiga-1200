// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.h
//      Purpose :   What the keyboard, mouse and gamepads do.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#pragma once
#include "common_module.h"

void INPInitialise(void);
void INPKey(uint8_t code,uint8_t modifiers,bool isDown);                            // As if one on the keyboard had
int INPGetFirstPort(void);                                                          // The first joystick's : 0 port 1, 1 port 2, 2 both
void INPSetFirstPort(int n);
int INPGetKeyJoystick(void);                                                        // The arrow keys are a joystick
void INPSetKeyJoystick(int on);
void INPUpdate(void);                                                               // Between frames
