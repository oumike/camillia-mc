// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0): the Web Mercator and fit
// math of src/ui/16_node_locate.inc, lifted out with no Arduino or meshcomod
// dependency so it can be host-tested.
#pragma once

#include <stdint.h>

// MeshCore adverts carry positions as degrees x 1e6. 0/0 is "no position",
// as is anything outside the globe.
bool mapPosE6Valid(int32_t lat_e6, int32_t lon_e6);
double mapE6ToDeg(int32_t v_e6);
// The GPS driver reports degrees x 1e7; adverts want x 1e6. Rounds to nearest.
int32_t mapE7ToE6(int32_t v_e7);

// Pixels across the whole world at a zoom: 256 px tiles, 2^zoom of them.
double mapWorldSize(int zoom);
// Lat/lon to Web Mercator world pixels at a zoom. Latitude clamps at the
// projection's +-85.05 degree limit; longitude wraps.
void mapLatLonToWorld(double lat, double lon, int zoom, double& worldX, double& worldY);
void mapWorldToLatLon(double worldX, double worldY, int zoom, double& lat, double& lon);

// The closest zoom in [zoomMin, zoomMax] at which a box spanning
// (spanX, spanY) zoom-0 world pixels fits inside fitW x fitH, or zoomMin when
// none does.
int mapFitZoom(double spanX, double spanY, double fitW, double fitH, int zoomMin, int zoomMax);
