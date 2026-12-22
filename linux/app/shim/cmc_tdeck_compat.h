// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// T-Deck-only names the shared UI calls without a board guard. camillia-mc's
// UI targets the T-Deck first; rather than add CardputerZero arms to UI files,
// the Linux build answers them here as absent hardware.
#include <stdint.h>

// The T-Deck keyboard's own backlight and matrix probe (src/keyboard.h, under
// DEVICE_TDECK). The CardputerZero keypad has no backlight to drive.
void tdeckKeyboardSetBacklight(uint8_t duty);
void tdeckKeyboardProbeRawMatrix(uint32_t ms);

// The T-Deck speaker's I2S pins (src/hal/hw_tdeck.h). Never reached: the I2S
// shim's i2s_driver_install() fails first, so the speaker reads as absent.
#ifndef TDECK_DAC_I2S_BCK
#define TDECK_DAC_I2S_BCK  (-1)
#define TDECK_DAC_I2S_WS   (-1)
#define TDECK_DAC_I2S_DOUT (-1)
#endif

