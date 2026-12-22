// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The ESP32-S3 ROM CRC, under its chip-specific path.
#include "../../rom/crc.h"
static inline uint32_t crc32_le(uint32_t crc, const uint8_t *buf, uint32_t len) {
    return esp_rom_crc32_le(crc, buf, len);
}
