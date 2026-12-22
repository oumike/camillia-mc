// SPDX-License-Identifier: GPL-3.0-or-later
// A minimal PNG writer for screenshots: 8-bit RGB from an RGB565 frame,
// zlib "stored" (uncompressed) blocks. No allocation; the caller sizes the
// buffer with pngRgbSize().
#pragma once
#include <stddef.h>
#include <stdint.h>

// Bytes pngEncodeRgb565() writes for a w x h image; 0 if w or h is not positive.
size_t pngRgbSize(int w, int h);

// Encodes w x h native-endian RGB565 pixels (row stride w) into out. Returns
// the bytes written, or 0 if the arguments are bad or cap is too small.
size_t pngEncodeRgb565(const uint16_t* px, int w, int h, uint8_t* out, size_t cap);
