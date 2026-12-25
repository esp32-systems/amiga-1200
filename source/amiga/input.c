// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   What the keyboard, mouse and gamepads do.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Every key goes to the Amiga, but for these :
//
//      Ctrl-Escape     Restart (as Ctrl and both Amiga keys do. Windows is Amiga, and so are Right Ctrl and Menu)
//      Ctrl-F12        The CPU's turbo, on or off
//

#include "amiga.h"
#include "amiga_module.h"
#include "usb_keycodes.h"
#include "input.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

static volatile bool resetWanted = false,turboWanted = false;
static volatile uint16_t keys[64];                                                  // From the keyboard's task to the Amiga's
static volatile uint32_t keysIn = 0,keysOut = 0;

/**
 * @brief      A key has gone down or up. (This is in the keyboard's task.)
 */
static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {
    #ifdef CPU_DEBUGGER
    if (isDown && DBGIsShowing()) return;                                           // They are the debugger's.
    #endif
    const bool ctrl = (modifiers & 0x11) != 0;
    if (isDown && code == KEY_ESC && ctrl) { resetWanted = true;return; }
    if (isDown && code == KEY_F12 && ctrl) { turboWanted = true;return; }
    if (keysIn - keysOut < 64) { keys[keysIn & 63] = code | (isDown ? 0x100 : 0);__sync_synchronize();keysIn++; }
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

static int _Pad(int n) {
    const HIDGAMEPAD *p = HIDReadGamepad(n);
    if (p == NULL || !p->connected) return 0;
    return (p->dy < 0 ? 1 : 0) | (p->dy > 0 ? 2 : 0) | (p->dx < 0 ? 4 : 0) | (p->dx > 0 ? 8 : 0) |
           ((p->buttons & (HIDPAD_A | HIDPAD_X)) ? 16 : 0) | ((p->buttons & (HIDPAD_B | HIDPAD_Y)) ? 32 : 0);
}

void INPUpdate(void) {
    static int lastPad[2] = { 0,0 };
    static int32_t lastX,lastY,lastButtons = 0;
    static bool wasMouse = false;
    while (keysOut != keysIn) { const uint16_t k = keys[keysOut & 63];keysOut++;KEYPressUSB(k & 0xFF,(k & 0x100) != 0); }
    for (int n = 0;n < 2;n++) {                                                     // The first is in port 2, as games want
        const int pad = _Pad(n);
        if (pad != lastPad[n]) { lastPad[n] = pad;CTRSetJoystick(1 - n,pad); }
    }
    int32_t x,y,buttons;
    if (HIDGetMouseMovement(&x,&y)) {                                               // How far, since it started
        if (wasMouse) CTRMoveMouse(x - lastX,y - lastY);
        lastX = x;lastY = y;wasMouse = true;
        HIDGetMouseStatus(NULL,NULL,&buttons);
        if (buttons != lastButtons) { lastButtons = buttons;CTRSetButtons(0,buttons); }
    }
    if (turboWanted) { turboWanted = false;AMISetTurbo((AMIGetTurbo() == 1) ? 4 : 1); }
    if (resetWanted) { resetWanted = false;AMIReset(false); }
}
