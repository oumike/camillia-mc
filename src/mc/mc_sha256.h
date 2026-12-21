// SPDX-License-Identifier: GPL-3.0-or-later
// SHA-256 (FIPS 180-4) with no platform dependency, so the host tests run the
// same code as the device.
#pragma once

#include <stddef.h>
#include <stdint.h>

void mcSha256(const void* data, size_t len, uint8_t out[32]);
