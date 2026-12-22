// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The CardputerZero's two builds: camillia-mc on its LCD (the launcher), and
// camillia-mc-desktop (CMC_DESKTOP) in a window on the Raspberry Pi desktop it
// shows on a monitor. The window shows the LCD's 320x170 UI at twice the size
// (any whole multiple once resized). The panel draws into czeroWindowFrame()
// instead of the framebuffer, an SDL thread shows it, and keys come from the
// window rather than the keypad's evdev device (which the desktop also reads).
// In the LCD build the window functions do nothing. Adapted from camillia-mt.
#include <stdint.h>

#include "hal/board.h"
#include "ui/keyboard.h"

#ifndef CMC_DESKTOP
#define CMC_DESKTOP 0
#endif

constexpr bool czeroWindowed() { return CMC_DESKTOP; }

// The panel's pixels, native RGB565, DEVICE_LCD_LANDSCAPE_W x _H.
uint16_t *czeroWindowFrame();
// Opens the window on its own thread; false if SDL could not.
bool czeroWindowOpen();
// 0 black .. 255 full: the backlight, which the window stands in for.
void czeroWindowSetLevel(uint8_t level);
// The window was closed: the app should save and leave.
bool czeroWindowClosed();

// Keys typed into the window, in the keypad's own terms.
bool czeroWindowTakeKey(KeyEvent &out);
bool czeroWindowEscDown();
