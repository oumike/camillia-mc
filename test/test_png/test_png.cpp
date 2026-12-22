// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <stdlib.h>
#include <string.h>
#include "png_rgb.h"

void setUp() {}
void tearDown() {}

static uint32_t be32(const uint8_t* p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

// Reference bytes from Python: zlib.compress(raw, 0) inside a standard PNG.
static void test_two_pixels_match_reference() {
  static const uint8_t kRef[] = {
      0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
      0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00, 0x00, 0x7b,
      0x40, 0xe8, 0xdd, 0x00, 0x00, 0x00, 0x12, 0x49, 0x44, 0x41, 0x54, 0x78, 0x01, 0x01, 0x07,
      0x00, 0xf8, 0xff, 0x00, 0xff, 0x00, 0x00, 0x00, 0xff, 0x00, 0x07, 0xff, 0x01, 0xff, 0xc5,
      0x0e, 0xe2, 0x6a, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
  const uint16_t px[2] = {0xF800, 0x07E0};  // pure red, pure green
  uint8_t out[128];
  TEST_ASSERT_EQUAL(sizeof kRef, pngRgbSize(2, 1));
  TEST_ASSERT_EQUAL(sizeof kRef, pngEncodeRgb565(px, 2, 1, out, sizeof out));
  TEST_ASSERT_EQUAL_MEMORY(kRef, out, sizeof kRef);
}

// A screen-sized frame spans several stored blocks: their lengths must add up
// to the raw scanlines and only the last may carry the final flag.
static void test_screen_frame_splits_into_stored_blocks() {
  const int w = 320, h = 240;
  uint16_t* px = (uint16_t*)calloc((size_t)w * h, 2);
  const size_t cap = pngRgbSize(w, h);
  uint8_t* out = (uint8_t*)malloc(cap);
  TEST_ASSERT_EQUAL(cap, pngEncodeRgb565(px, w, h, out, cap));

  const uint8_t* idat = out + 8 + 25;
  TEST_ASSERT_EQUAL_MEMORY("IDAT", idat + 4, 4);
  const uint8_t* p = idat + 8 + 2;
  size_t total = 0;
  int blocks = 0;
  for (;;) {
    const bool last = p[0] & 1;
    const size_t n = p[1] | (p[2] << 8);
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, (uint16_t)(n ^ (p[3] | (p[4] << 8))));
    total += n;
    blocks++;
    p += 5 + n;
    if (last) break;
  }
  TEST_ASSERT_EQUAL((size_t)h * (1 + w * 3), total);
  TEST_ASSERT_EQUAL(4, blocks);
  TEST_ASSERT_EQUAL_MEMORY("IEND", out + cap - 8, 4);
  free(px);
  free(out);
}

static void test_rejects_small_buffer_and_bad_size() {
  const uint16_t px[1] = {0};
  uint8_t out[64];
  TEST_ASSERT_EQUAL(0, pngEncodeRgb565(px, 1, 1, out, pngRgbSize(1, 1) - 1));
  TEST_ASSERT_EQUAL(0, pngRgbSize(0, 5));
  TEST_ASSERT_EQUAL(0, pngEncodeRgb565(px, -1, 1, out, sizeof out));
  TEST_ASSERT_EQUAL(0, pngEncodeRgb565(nullptr, 1, 1, out, sizeof out));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_two_pixels_match_reference);
  RUN_TEST(test_screen_frame_splits_into_stored_blocks);
  RUN_TEST(test_rejects_small_buffer_and_bad_size);
  return UNITY_END();
}
