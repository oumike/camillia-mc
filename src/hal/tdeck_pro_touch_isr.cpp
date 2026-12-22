// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
#include <Arduino.h>

DRAM_ATTR volatile bool g_tdeckProTouchIrq = false;

void IRAM_ATTR tdeckProTouchInterrupt() {
    g_tdeckProTouchIrq = true;
}