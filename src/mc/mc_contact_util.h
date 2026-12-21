// SPDX-License-Identifier: GPL-3.0-or-later
// Contact display helpers with no Arduino or meshcomod dependency (host-tested).
#pragma once

#include <stddef.h>
#include <stdint.h>

// meshcomod's ADV_TYPE_* values (helpers/AdvertDataHelpers.h); mc_mesh.cpp
// checks they still match.
enum : uint8_t { MC_TYPE_NONE = 0, MC_TYPE_CHAT = 1, MC_TYPE_REPEATER = 2, MC_TYPE_ROOM = 3, MC_TYPE_SENSOR = 4 };
// meshcomod's OUT_PATH_UNKNOWN: no direct route known, messages flood.
#define MC_OUT_PATH_UNKNOWN 0xFF

// A contact's out_path_len is packed: hop count in the low six bits, bytes per
// hop hash minus one in the top two. -1 when no path is known.
int mcPathHops(uint8_t out_path_len);
// "flood", "direct" (a neighbour), "1 hop" or "N hops".
void mcFormatRoute(uint8_t out_path_len, char* out, size_t cap);
// The hop hashes as hex, "A1 > 3F > 07" (or "A1B2 > ..." for wider hashes),
// "flood" or "direct" when there are none. path holds at least the hop bytes.
void mcFormatPath(const uint8_t* path, uint8_t out_path_len, char* out, size_t cap);
// How long ago `then` was, both epoch seconds: "now", "5m", "3h", "2d"; "-"
// when then is 0. A time ahead of now (clock skew) reads "now".
void mcFormatAge(uint32_t now, uint32_t then, char* out, size_t cap);
// "Chat", "Repeater", "Room", "Sensor" or "Unknown".
const char* mcContactTypeName(uint8_t type);
