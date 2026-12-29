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
//      F12             The menu (and so does Print Screen)
//      F11             The next disk of the game, in DF0. With Ctrl, in DF1
//
//      The arrows, Right Ctrl and Right Alt can be a joystick instead (in the menu), in the first joystick's port.
//

#include "amiga.h"
#include "amiga_module.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"
#include "floppy_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

static volatile bool resetWanted = false,turboWanted = false;
static volatile int diskWanted = -1;
#define BOTH_PORTS      (2)
static int firstPort = 1,keyJoystick = 0;
static volatile int keyPad = 0;                                                     // What those keys say
static volatile uint16_t keys[64];                                                  // From the keyboard's task to the Amiga's
static volatile uint32_t keysIn = 0,keysOut = 0;

/**
 * @brief      A key has gone down or up. (This is in the keyboard's task.)
 */
static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {
    #ifdef CPU_DEBUGGER
    if (isDown && DBGIsShowing()) { DBGKeyPressed(code);return; }                   // They are the debugger's.
    #endif
    const bool ctrl = (modifiers & 0x11) != 0;
    if (isDown && code == KEY_ESC && ctrl) { resetWanted = true;return; }
    if (isDown && code == KEY_F12 && ctrl) { turboWanted = true;return; }
    if (!isDown || !ctrl) if (isDown ? MENKey(code) : false) return;
    #ifdef CPU_DEBUGGER
    if (isDown) DBGKeyPressed(code);
    #endif
    if (code == KEY_F11) { if (isDown) diskWanted = ctrl ? 1 : 0;return; }
    if (keyJoystick) {
        static const uint8_t pads[6] = { KEY_UP,KEY_DOWN,KEY_LEFT,KEY_RIGHT,KEY_RIGHTCTRL,KEY_RIGHTALT };
        static const uint8_t others[5] = { KEY_S,KEY_D,KEY_A,KEY_Z,KEY_ENTER };     // A CD32's yellow, green, right, left and play
        for (int i = 0;i < 5 && AMIGetModel() == 32;i++) if (code == others[i]) { keyPad = isDown ? keyPad | (0x80 << i) : keyPad & ~(0x80 << i);return; }
        for (int i = 0;i < 6;i++) if (code == pads[i]) { keyPad = isDown ? keyPad | (1 << i) : keyPad & ~(1 << i);return; }
    }
    if (keysIn - keysOut < 64) { keys[keysIn & 63] = code | (isDown ? 0x100 : 0);__sync_synchronize();keysIn++; }
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }
void INPKey(uint8_t code,uint8_t modifiers,bool isDown) { _KeyChanged(code,modifiers,isDown); }
int INPGetFirstPort(void) { return firstPort; }
void INPSetFirstPort(int n) { firstPort = (n >= 0 && n <= BOTH_PORTS) ? n : 1;CTRSetJoystick(0,0);CTRSetJoystick(1,0); }
int INPGetKeyJoystick(void) { return keyJoystick; }
void INPSetKeyJoystick(int on) { keyJoystick = on != 0;keyPad = 0; }

static int _Pad(int n) {
    const HIDGAMEPAD *p = HIDReadGamepad(n);
    if (p == NULL || !p->connected) return 0;
    const bool isCD = AMIGetModel() == 32;                                          // Its pad has a button for each. Others only have 2
    return (p->dy < 0 ? 1 : 0) | (p->dy > 0 ? 2 : 0) | (p->dx < 0 ? 4 : 0) | (p->dx > 0 ? 8 : 0) |
           ((p->buttons & (isCD ? HIDPAD_A : HIDPAD_A | HIDPAD_X)) ? 16 : 0) | ((p->buttons & (isCD ? HIDPAD_B : HIDPAD_B | HIDPAD_Y)) ? 32 : 0) |
           ((p->buttons & HIDPAD_Y) ? 0x80 : 0) | ((p->buttons & HIDPAD_X) ? 0x100 : 0) | ((p->buttons & HIDPAD_RB) ? 0x200 : 0) |
           ((p->buttons & HIDPAD_LB) ? 0x400 : 0) | ((p->buttons & HIDPAD_MENU) ? 0x800 : 0);
}

/**
 * @brief      A port's gamepad : 0 the first, 1 the second. The first has both ports, if that was chosen and there is no second.
 */
static int _PadFor(int port) {
    const HIDGAMEPAD *second = HIDReadGamepad(1);
    if (firstPort == BOTH_PORTS) return (port == 1 || second == NULL || !second->connected) ? 0 : 1;
    return (port == firstPort) ? 0 : 1;
}

void INPUpdate(void) {
    static int lastPad[2] = { 0,0 };
    static int32_t lastX,lastY,lastButtons = 0;
    static bool wasMouse = false;
    while (keysOut != keysIn) { const uint16_t k = keys[keysOut & 63];keysOut++;KEYPressUSB(k & 0xFF,(k & 0x100) != 0); }
    for (int port = 0;port < 2;port++) {                                            // The first is in port 2, as games want, or the other, or both
        const int n = _PadFor(port),pad = _Pad(n) | ((n == 0) ? keyPad : 0);
        if (pad != lastPad[port]) { lastPad[port] = pad;CTRSetJoystick(port,pad); }
    }
    int32_t x,y,buttons;
    if (HIDGetMouseMovement(&x,&y)) {                                               // How far, since it started
        if (wasMouse) CTRMoveMouse(x - lastX,y - lastY);
        lastX = x;lastY = y;wasMouse = true;
        HIDGetMouseStatus(NULL,NULL,&buttons);
        buttons = (buttons & 1) | ((buttons & 4) >> 1) | ((buttons & 2) << 1);  // Here 2 is the right one, and 4 the middle one.
        if (buttons != lastButtons) { lastButtons = buttons;CTRSetButtons(0,buttons); }
    }
    if (diskWanted >= 0) { const int n = diskWanted;diskWanted = -1;if (FLPNextDisk(n)) LOG("DF%d : %s",n,FLPWhere(n)); }
    if (turboWanted) { turboWanted = false;AMISetTurbo((AMIGetTurbo() == 1) ? 4 : 1); }
    if (resetWanted) { resetWanted = false;AMIReset(false); }
}
