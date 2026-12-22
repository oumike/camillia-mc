// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Included ahead of every C++ source of the Linux build (linux/CMakeLists.txt),
// as the Arduino framework's own headers are on the ESP32 builds: meshcomod's
// sources assume Arduino.h (random(), min/max, ltoa) without always including
// it, and pick their filesystem type by platform, which has no Linux arm.
#include <Arduino.h>
#include <FS.h>
#include <SPI.h>
#include "cmc_tdeck_compat.h"
#include "stdlib_noniso.h"

// helpers/IdentityStore.h's ESP32 choice; the shim's fs::FS is a directory on
// disk (app/fs_linux.cpp).
#define FILESYSTEM fs::FS
