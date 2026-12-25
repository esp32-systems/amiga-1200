// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      amiga_controls.c
//      Purpose :   The keyboard, mouse and joysticks.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
#include <string.h>
#include <stdlib.h>
#include "amiga_module.h"
#include "cia_module.h"
#include "usb_keycodes.h"

// *******************************************************************************************
//
//                                          Keyboard
//
//      It sends a code down the CIA's serial line, then waits for the pin to be held low by the Amiga for a while.
//
// *******************************************************************************************

#define QUEUE               (64)
#define SENDING             (BUS_CLOCK / 1000)                                      // A byte takes about this long
#define TIMEOUT             (BUS_CLOCK / 7)                                         // No answer in 143ms : it is sent again

static uint8_t queue[QUEUE];
static int queueIn = 0,queueOut = 0;
static bool isWaiting = false,isLow = false;
static uint8_t isDownNow[0x80 / 8];
static char *typing = NULL;
static int typed = 0,typeWait = 0,typeState = 0;

static void _Queue(uint8_t d) {
    if (((queueIn + 1) % QUEUE) == queueOut) return;
    queue[queueIn] = d;queueIn = (queueIn + 1) % QUEUE;
    if (!isWaiting && bus.due[EVENT_KEYBOARD] == BUS_NEVER) BUSSchedule(EVENT_KEYBOARD,BUSTime() + SENDING);
}

void KEYReset(void) {
    queueIn = queueOut = 0;isWaiting = isLow = false;
    memset(isDownNow,0,sizeof(isDownNow));
    BUSSchedule(EVENT_KEYBOARD,BUS_NEVER);
    _Queue(0xFD);_Queue(0xFE);                                                      // It says hello : keys held down, none
    BUSSchedule(EVENT_KEYBOARD,BUSTime() + BUS_CLOCK);                              // after its own test
}

void KEYEvent(void) {
    BUSSchedule(EVENT_KEYBOARD,BUS_NEVER);
    if (queueIn == queueOut) { isWaiting = false;return; }
    const uint8_t d = queue[queueOut];
    cia1.serial = ~((d << 1) | (d >> 7));                                           // Bit 7, up or down, goes last ; all inverted
    CIAFlag(&cia1,3);
    isWaiting = true;
    BUSSchedule(EVENT_KEYBOARD,BUSTime() + TIMEOUT);
}

void KEYHandshake(bool isOutput) {
    if (isLow && !isOutput && isWaiting) {                                          // Taken
        isWaiting = false;queueOut = (queueOut + 1) % QUEUE;
        BUSSchedule(EVENT_KEYBOARD,(queueIn != queueOut) ? BUSTime() + SENDING : BUS_NEVER);
    }
    isLow = isOutput;
}

void KEYPress(uint8_t code,bool isDown) {
    code &= 0x7F;
    const uint8_t bit = 1 << (code & 7);
    if (((isDownNow[code >> 3] & bit) != 0) == isDown) return;
    isDownNow[code >> 3] ^= bit;
    _Queue(code | (isDown ? 0 : 0x80));
}

#define NONE                (0xFF)
static uint8_t _FromUSB(uint8_t k) {
    static const uint8_t letters[26] = { 0x20,0x35,0x33,0x22,0x12,0x23,0x24,0x25,0x17,0x26,0x27,0x28,0x37,0x36,0x18,0x19,0x10,0x13,0x21,0x14,0x16,0x34,0x11,0x32,0x15,0x31 };
    static const uint8_t rest[] = {                                                 // From $1E
        0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,                          // 1 to 0
        0x44,0x45,0x41,0x42,0x40,0x0B,0x0C,0x1A,0x1B,0x0D,0x2B,0x29,0x2A,0x00,0x38,0x39,0x3A,0x62, // Return Esc BS Tab Space - = [ ] \ # ; ' ` , . / Caps
        0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,NONE,NONE,                // F1 to F12
        NONE,NONE,NONE,NONE,0x5F,NONE,0x46,NONE,NONE,0x4E,0x4F,0x4D,0x4C };         // Print Scroll Pause Insert Home(Help) PgUp Del End PgDn right left down up
    static const uint8_t pad[] = { NONE,0x5C,0x5D,0x4A,0x5E,0x43,0x1D,0x1E,0x1F,0x2D,0x2E,0x2F,0x3D,0x3E,0x3F,0x0F,0x3C,0x30 }; // From $53
    static const uint8_t modifiers[] = { 0x63,0x60,0x64,0x66,0x63,0x61,0x65,0x67 };
    if (k >= 0x04 && k < 0x1E) return letters[k - 4];
    if (k >= 0x1E && k < 0x1E + sizeof(rest)) return rest[k - 0x1E];
    if (k >= 0x53 && k < 0x53 + sizeof(pad)) return pad[k - 0x53];
    if (k >= 0xE0 && k < 0xE8) return modifiers[k - 0xE0];
    return NONE;
}

void KEYPressUSB(uint8_t usbCode,bool isDown) {
    const uint8_t code = _FromUSB(usbCode);
    if (code != NONE) KEYPress(code,isDown);
    if ((isDownNow[0x63 >> 3] & 8) && (isDownNow[0x66 >> 3] & 0x40) && (isDownNow[0x67 >> 3] & 0x80)) AMIReset(false); // Ctrl and both Amigas
}

//
//      Typing, for tests : a key down for 2 frames, and up for 2.
//
void KEYType(const char *text) { free(typing);typing = strdup(text);typed = 0;typeState = 0; }
bool KEYIsTyping(void) { return typing != NULL; }

static bool _FromCharacter(char c,uint8_t *usb,bool *isShifted) {
    static const char plain[] = "1234567890\n\033\b\t -=[]\\#;'`,./",shifted[] = "!@#$%^&*()\n\033\b\t _+{}|~:\"~<>?";
    *isShifted = c >= 'A' && c <= 'Z';
    if (*isShifted) c += 32;
    if (c >= 'a' && c <= 'z') { *usb = 4 + c - 'a';return true; }
    const char *p = strchr(plain,c);
    if (p != NULL && c != '\0') { *usb = 0x1E + (p - plain);return true; }
    p = strchr(shifted,c);
    if (p == NULL || c == '\0') return false;
    *usb = 0x1E + (p - shifted);*isShifted = true;
    return true;
}

static void _TypeFrame(void) {
    if (typing == NULL || --typeWait > 0) return;
    typeWait = 2;
    uint8_t usb;
    bool isShifted;
    const char c = typing[typed];
    if (c == '\0') { free(typing);typing = NULL;return; }
    if (!_FromCharacter(c,&usb,&isShifted)) { typed++;return; }
    switch (typeState++) {
        case 0:     if (isShifted) KEYPress(0x60,true);break;
        case 1:     KEYPressUSB(usb,true);break;
        case 2:     KEYPressUSB(usb,false);break;
        default:    if (isShifted) KEYPress(0x60,false);typeState = 0;typed++;break;
    }
}

// *******************************************************************************************
//
//                                      Mouse and joysticks
//
// *******************************************************************************************

static struct { uint8_t x,y;int buttons,joystick;int moveX,moveY; } port[2];
static uint16_t pot = 0;

//
//      A CD32's pad has 7 buttons. When a program holds pin 5 low the fire button's pin is a clock instead, and they come out of
//      the second button's : blue, red, yellow, green, the right shoulder, the left, and play. Then a 1, which says what it is, and 0s.
//
static int shifted[2] = { 0,0 };
static uint8_t clocks = 0xC0;
static bool isPad[2] = { false,true };                                              // Port 1 has a mouse, until a joystick is moved there

static bool _IsShifting(int n) { return (pot & (0x0200 << (n * 4))) && !(pot & (0x0100 << (n * 4))); }

static bool _PadBit(int n) {
    static const uint16_t order[7] = { 0x20,0x10,0x80,0x100,0x200,0x400,0x800 };
    return (shifted[n] < 7) ? !(port[n].joystick & order[shifted[n]]) : shifted[n] == 7;
}

void CTRClock(uint8_t pins) {                                                       // Bits 6 and 7, as put out
    for (int n = 0;n < 2;n++) if (_IsShifting(n) && (pins & ~clocks & (0x40 << n)) && shifted[n] < 8) shifted[n]++;
    clocks = pins;
}

void CTRMoveMouse(int dx,int dy) { isPad[0] = false;port[0].moveX += dx;port[0].moveY += dy; }
void CTRSetButtons(int n,int buttons) { port[n].buttons = buttons; }
void CTRSetJoystick(int n,int bits) { port[n].joystick = bits;if (bits != 0) isPad[n] = true; }

/**
 * @brief      Each frame : the mouse goes on by as much as a program can follow, and typing.
 */
void CTRFrame(void) {
    for (int n = 0;n < 2;n++) {
        int x = port[n].moveX,y = port[n].moveY;
        x = (x > 100) ? 100 : (x < -100) ? -100 : x;y = (y > 100) ? 100 : (y < -100) ? -100 : y;
        port[n].x += x;port[n].y += y;port[n].moveX -= x;port[n].moveY -= y;
    }
    _TypeFrame();
}

uint16_t CTRReadPort(int n) {
    uint8_t x = port[n].x,y = port[n].y;
    const int j = port[n].joystick;
    if (j & 15) {                                                                   // The switches are the counters' low bits, crossed
        const int right = (j >> 3) & 1,left = (j >> 2) & 1,down = (j >> 1) & 1,up = j & 1;
        x = (x & 0xFC) | (right << 1) | (right ^ down);y = (y & 0xFC) | (left << 1) | (left ^ up);
    }
    return (y << 8) | x;
}

void CTRTestCounters(uint16_t d) {
    for (int n = 0;n < 2;n++) { port[n].x = (port[n].x & 3) | (d & 0xFC);port[n].y = (port[n].y & 3) | ((d >> 8) & 0xFC); }
}

uint8_t CTRFire(void) {
    uint8_t d = 0xC0;
    for (int n = 0;n < 2;n++) if ((port[n].buttons & 1) || ((port[n].joystick & 0x10) && !_IsShifting(n))) d &= ~(0x40 << n);
    return d;
}

void CTRWritePot(uint16_t d) {
    pot = d;
    for (int n = 0;n < 2;n++) if (!_IsShifting(n)) shifted[n] = 0;
}

/**
 * @brief      The other buttons pull the paddle pins down. A pin put out as 0 is 0.
 */
uint16_t CTRReadPot(void) {
    uint16_t d = 0x5500;
    for (int i = 0;i < 4;i++) if ((pot & (0x0200 << (i * 2))) && !(pot & (0x0100 << (i * 2)))) d &= ~(0x0100 << (i * 2));
    for (int n = 0;n < 2;n++) {
        if ((port[n].buttons & 2) || (_IsShifting(n) ? isPad[n] && !_PadBit(n) : (port[n].joystick & 0x20) != 0)) d &= ~(0x0400 << (n * 4));
        if ((port[n].buttons & 4) || (port[n].joystick & 0x40)) d &= ~(0x0100 << (n * 4));
    }
    return d;
}
