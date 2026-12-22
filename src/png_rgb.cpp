// SPDX-License-Identifier: GPL-3.0-or-later
#include "png_rgb.h"

#include <string.h>

namespace {

constexpr size_t kMaxStored = 65535;

uint32_t crc32Update(uint32_t crc, const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
  }
  return crc;
}

struct Writer {
  uint8_t* out;
  size_t at;
  void byte(uint8_t b) { out[at++] = b; }
  void be32(uint32_t v) {
    byte(v >> 24); byte(v >> 16); byte(v >> 8); byte(v);
  }
  void bytes(const void* p, size_t n) { memcpy(out + at, p, n); at += n; }
  // Chunk CRC covers type and data, which end at the writer's position.
  void crcFrom(size_t typeAt) {
    be32(crc32Update(0xFFFFFFFFu, out + typeAt, at - typeAt) ^ 0xFFFFFFFFu);
  }
};

size_t rawSize(int w, int h) { return (size_t)h * (1 + (size_t)w * 3); }

}  // namespace

size_t pngRgbSize(int w, int h) {
  if (w <= 0 || h <= 0) return 0;
  const size_t raw = rawSize(w, h);
  const size_t blocks = (raw + kMaxStored - 1) / kMaxStored;
  const size_t zlib = 2 + raw + blocks * 5 + 4;
  return 8 + (12 + 13) + (12 + zlib) + 12;
}

size_t pngEncodeRgb565(const uint16_t* px, int w, int h, uint8_t* out, size_t cap) {
  const size_t need = pngRgbSize(w, h);
  if (!px || !out || need == 0 || cap < need) return 0;

  static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  Writer wr{out, 0};
  wr.bytes(kSig, sizeof kSig);

  wr.be32(13);
  size_t t = wr.at;
  wr.bytes("IHDR", 4);
  wr.be32((uint32_t)w);
  wr.be32((uint32_t)h);
  wr.byte(8);  // bit depth
  wr.byte(2);  // truecolour RGB
  wr.byte(0); wr.byte(0); wr.byte(0);
  wr.crcFrom(t);

  const size_t raw = rawSize(w, h);
  const size_t zlibLen = need - 8 - 25 - 12 - 12;
  wr.be32((uint32_t)zlibLen);
  t = wr.at;
  wr.bytes("IDAT", 4);
  wr.byte(0x78);
  wr.byte(0x01);

  // The scanlines are streamed into stored blocks, each at most kMaxStored
  // bytes; a block boundary can fall anywhere in a row.
  uint32_t a = 1, b = 0;
  size_t left = raw, inBlock = 0;
  auto emit = [&](uint8_t v) {
    if (inBlock == 0) {
      const size_t n = left < kMaxStored ? left : kMaxStored;
      wr.byte(left == n ? 1 : 0);
      wr.byte(n & 0xFF); wr.byte(n >> 8);
      wr.byte(~n & 0xFF); wr.byte((~n >> 8) & 0xFF);
      inBlock = n;
    }
    wr.byte(v);
    a = (a + v) % 65521u;
    b = (b + a) % 65521u;
    inBlock--;
    left--;
  };
  for (int y = 0; y < h; y++) {
    emit(0);  // filter: none
    const uint16_t* row = px + (size_t)y * (size_t)w;
    for (int x = 0; x < w; x++) {
      const uint16_t c = row[x];
      const uint8_t r5 = c >> 11, g6 = (c >> 5) & 0x3F, b5 = c & 0x1F;
      emit((uint8_t)((r5 << 3) | (r5 >> 2)));
      emit((uint8_t)((g6 << 2) | (g6 >> 4)));
      emit((uint8_t)((b5 << 3) | (b5 >> 2)));
    }
  }
  wr.be32((b << 16) | a);
  wr.crcFrom(t);

  wr.be32(0);
  t = wr.at;
  wr.bytes("IEND", 4);
  wr.crcFrom(t);
  return wr.at;
}
