// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0); see map_math.h.
#include "map_math.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static constexpr double kTilePx = 256.0;
static constexpr double kMercatorLatMax = 85.05112878;

bool mapPosE6Valid(int32_t lat_e6, int32_t lon_e6) {
  if (lat_e6 == 0 && lon_e6 == 0) return false;
  return lat_e6 >= -90000000 && lat_e6 <= 90000000 && lon_e6 >= -180000000 &&
         lon_e6 <= 180000000;
}

double mapE6ToDeg(int32_t v_e6) { return (double)v_e6 / 1e6; }

int32_t mapE7ToE6(int32_t v_e7) {
  return (int32_t)(v_e7 >= 0 ? (v_e7 + 5) / 10 : (v_e7 - 5) / 10);
}

double mapWorldSize(int zoom) { return ldexp(kTilePx, zoom); }

void mapLatLonToWorld(double lat, double lon, int zoom, double& worldX, double& worldY) {
  if (lat > kMercatorLatMax) lat = kMercatorLatMax;
  if (lat < -kMercatorLatMax) lat = -kMercatorLatMax;
  lon = fmod(lon + 180.0, 360.0);
  if (lon < 0.0) lon += 360.0;
  lon -= 180.0;

  const double worldSize = mapWorldSize(zoom);
  const double sinLat = sin(lat * M_PI / 180.0);
  worldX = (lon + 180.0) / 360.0 * worldSize;
  worldY = (0.5 - log((1.0 + sinLat) / (1.0 - sinLat)) / (4.0 * M_PI)) * worldSize;
}

void mapWorldToLatLon(double worldX, double worldY, int zoom, double& lat, double& lon) {
  const double worldSize = mapWorldSize(zoom);
  worldX = fmod(worldX, worldSize);
  if (worldX < 0.0) worldX += worldSize;
  if (worldY < 0.0) worldY = 0.0;
  if (worldY > worldSize) worldY = worldSize;

  lon = worldX / worldSize * 360.0 - 180.0;
  const double mercator = M_PI * (1.0 - 2.0 * worldY / worldSize);
  lat = atan(sinh(mercator)) * 180.0 / M_PI;
}

int mapFitZoom(double spanX, double spanY, double fitW, double fitH, int zoomMin, int zoomMax) {
  for (int z = zoomMax; z > zoomMin; z--) {
    const double scale = ldexp(1.0, z);
    if (spanX * scale <= fitW && spanY * scale <= fitH) return z;
  }
  return zoomMin;
}
