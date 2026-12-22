// SPDX-License-Identifier: GPL-3.0-or-later
// mc_companion.h on the CardputerZero. The ESP32 builds' companion link runs
// over NimBLE and the USB serial port, neither of which this app has, so here
// both transports stay off and report so; the settings screens show them as
// off. src/mc/mc_companion.cpp is left out of the Linux build
// (linux/CMakeLists.txt).
#include "mc/mc_companion.h"

void mcCompanionBegin(McMesh &) {}
void mcCompanionLoop() {}
bool mcCompanionBleOn() { return false; }
bool mcCompanionSetBle(bool) { return false; }
bool mcCompanionUsbOn() { return false; }
void mcCompanionSetUsb(bool) {}
uint32_t mcCompanionPin() { return 0; }
bool mcCompanionSetPin(uint32_t) { return false; }
bool mcCompanionBleConnected() { return false; }
bool mcCompanionUsbConnected() { return false; }
bool mcCompanionUsbActive() { return false; }
