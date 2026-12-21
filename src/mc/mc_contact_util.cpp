// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_contact_util.h"

#include <stdio.h>
#include <string.h>

static constexpr int kMaxPathBytes = 64;  // meshcomod MAX_PATH_SIZE

int mcPathHops(uint8_t out_path_len) {
  if (out_path_len == MC_OUT_PATH_UNKNOWN) return -1;
  return out_path_len & 0x3F;
}

void mcFormatRoute(uint8_t out_path_len, char* out, size_t cap) {
  if (!out || cap == 0) return;
  const int hops = mcPathHops(out_path_len);
  if (hops < 0) {
    snprintf(out, cap, "flood");
  } else if (hops == 0) {
    snprintf(out, cap, "direct");
  } else {
    snprintf(out, cap, hops == 1 ? "%d hop" : "%d hops", hops);
  }
}

void mcFormatPath(const uint8_t* path, uint8_t out_path_len, char* out, size_t cap) {
  if (!out || cap == 0) return;
  out[0] = '\0';
  const int hops = mcPathHops(out_path_len);
  if (hops <= 0 || !path) {
    mcFormatRoute(out_path_len, out, cap);
    return;
  }
  const int hash = (out_path_len >> 6) + 1;
  size_t pos = 0;
  for (int h = 0; h < hops && (h + 1) * hash <= kMaxPathBytes; h++) {
    // Each hop is "XX" per hash byte, plus " > " before all but the first.
    const size_t need = (h > 0 ? 3 : 0) + 2 * (size_t)hash;
    if (pos + need >= cap) break;  // keep whole hops only
    if (h > 0) {
      memcpy(out + pos, " > ", 3);
      pos += 3;
    }
    for (int b = 0; b < hash; b++) {
      snprintf(out + pos, cap - pos, "%02X", path[h * hash + b]);
      pos += 2;
    }
  }
  out[pos] = '\0';
}

void mcFormatAge(uint32_t now, uint32_t then, char* out, size_t cap) {
  if (!out || cap == 0) return;
  if (then == 0) {
    snprintf(out, cap, "-");
    return;
  }
  const uint32_t d = now > then ? now - then : 0;
  if (d < 60) {
    snprintf(out, cap, "now");
  } else if (d < 3600) {
    snprintf(out, cap, "%um", (unsigned)(d / 60));
  } else if (d < 86400) {
    snprintf(out, cap, "%uh", (unsigned)(d / 3600));
  } else {
    snprintf(out, cap, "%ud", (unsigned)(d / 86400));
  }
}

const char* mcContactTypeName(uint8_t type) {
  switch (type) {
    case MC_TYPE_CHAT:     return "Chat";
    case MC_TYPE_REPEATER: return "Repeater";
    case MC_TYPE_ROOM:     return "Room";
    case MC_TYPE_SENSOR:   return "Sensor";
    default:               return "Unknown";
  }
}
