// SPDX-License-Identifier: GPL-3.0-or-later
// Companion link: the MeshCore phone app connects over BLE (Nordic UART, PIN
// pairing) or USB serial and drives this node as it would stock companion
// firmware. Phone sends go through McMesh/McStore like device sends, and
// received messages still show on the device.
//
// Command handling adapted from meshcomod examples/companion_radio/MyMesh.cpp
// (MIT, MeshCore) and the transport handling from wadamesh
// helpers/esp32/MultiTransportCompanionInterface (GPL-3.0, ALLFATHER-BV).
#pragma once

#include <stdint.h>

class McMesh;

// The channel slots the phone sees: the same ones the UI shows (MESH_CHANNELS
// in config.h, which main_lvgl.cpp checks against this).
#if defined(DEVICE_CARDPUTER_LORA_HAT)
constexpr uint8_t kMcPhoneChannels = 8;
#else
constexpr uint8_t kMcPhoneChannels = 40;
#endif

// Call once, after McMesh::begin(). Starts the transports the prefs enable.
void mcCompanionBegin(McMesh& mesh);
// Call from loop() on loopTask after McMesh::loop().
void mcCompanionLoop();

// Settings. These run on loopTask, as the UI does.
bool mcCompanionBleOn();
// False (and BLE stays off) when there is not enough internal heap to start it.
bool mcCompanionSetBle(bool on);
bool mcCompanionUsbOn();
void mcCompanionSetUsb(bool on);
// The BLE pairing PIN (six digits). 0 picks a new random one.
uint32_t mcCompanionPin();
bool mcCompanionSetPin(uint32_t pin);
bool mcCompanionBleConnected();
bool mcCompanionUsbConnected();
// The USB serial port belongs to the companion: the serial CLI must not read it.
bool mcCompanionUsbActive();
