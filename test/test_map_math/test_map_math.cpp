// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <math.h>
#include "map_math.h"

// Unity is built without double support here.
#define ASSERT_NEAR(eps, want, got) TEST_ASSERT_TRUE_MESSAGE(fabs((want) - (got)) <= (eps), #got)

void setUp() {}
void tearDown() {}

static void test_e6_positions() {
  TEST_ASSERT_FALSE(mapPosE6Valid(0, 0));
  TEST_ASSERT_TRUE(mapPosE6Valid(0, 1));
  TEST_ASSERT_TRUE(mapPosE6Valid(51500000, -120000));
  TEST_ASSERT_FALSE(mapPosE6Valid(91000000, 0));
  TEST_ASSERT_FALSE(mapPosE6Valid(0, -181000000));
  ASSERT_NEAR(1e-12, -0.12, mapE6ToDeg(-120000));
  TEST_ASSERT_EQUAL_INT32(515000000 / 10, mapE7ToE6(515000000));
  TEST_ASSERT_EQUAL_INT32(1234568, mapE7ToE6(12345675));
  TEST_ASSERT_EQUAL_INT32(-1234568, mapE7ToE6(-12345675));
  TEST_ASSERT_EQUAL_INT32(0, mapE7ToE6(4));
}

static void test_mercator_round_trip() {
  double x, y;
  mapLatLonToWorld(0.0, 0.0, 0, x, y);
  ASSERT_NEAR(1e-9, 128.0, x);
  ASSERT_NEAR(1e-9, 128.0, y);
  // OSM tile for London (51.5074, -0.1278) at z13 is 4093/2724.
  mapLatLonToWorld(51.5074, -0.1278, 13, x, y);
  TEST_ASSERT_EQUAL_INT(4093, (int)(x / 256.0));
  TEST_ASSERT_EQUAL_INT(2724, (int)(y / 256.0));
  double lat, lon;
  mapWorldToLatLon(x, y, 13, lat, lon);
  ASSERT_NEAR(1e-7, 51.5074, lat);
  ASSERT_NEAR(1e-7, -0.1278, lon);
  // Longitude wraps; latitude clamps at the projection's limit.
  mapLatLonToWorld(0.0, 190.0, 1, x, y);
  ASSERT_NEAR(1e-6, (10.0 / 360.0) * 512.0, x);
  mapLatLonToWorld(89.9, 0.0, 2, x, y);
  ASSERT_NEAR(1e-3, 0.0, y);
}

static void test_fit_zoom() {
  // A box 1 zoom-0 px wide fits 264 px at z8 (256 px) but not z9.
  TEST_ASSERT_EQUAL_INT(8, mapFitZoom(1.0, 0.5, 264.0, 184.0, 2, 15));
  // Capped at the maximum; a single point never zooms past it.
  TEST_ASSERT_EQUAL_INT(15, mapFitZoom(0.0, 0.0, 264.0, 184.0, 2, 15));
  // Nothing fits: the minimum.
  TEST_ASSERT_EQUAL_INT(2, mapFitZoom(256.0, 256.0, 264.0, 184.0, 2, 15));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_e6_positions);
  RUN_TEST(test_mercator_round_trip);
  RUN_TEST(test_fit_zoom);
  return UNITY_END();
}
