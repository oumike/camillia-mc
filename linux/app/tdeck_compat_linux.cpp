// SPDX-License-Identifier: GPL-3.0-or-later
// No-op answers for the T-Deck-only calls in shim/cmc_tdeck_compat.h.
#include <Arduino.h>

void tdeckKeyboardSetBacklight(uint8_t) {}

void tdeckKeyboardProbeRawMatrix(uint32_t) {
    Serial.println("[keys] no key matrix to probe on this board");
}
