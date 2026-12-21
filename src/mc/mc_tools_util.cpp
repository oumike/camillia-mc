// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_tools_util.h"

#include <string.h>

float mcAirPct(uint32_t prevMs, uint32_t curMs, uint32_t dtMs) {
  if (dtMs == 0 || curMs < prevMs) return 0.0f;
  const float pct = 100.0f * (float)(curMs - prevMs) / (float)dtMs;
  return pct > 100.0f ? 100.0f : pct;
}

void mcBuildDiscoverReq(uint32_t tag, uint8_t out[kMcDiscoverReqLen]) {
  out[0] = 0x80 | 1;   // NODE_DISCOVER_REQ, prefix only
  out[1] = 0xFF;       // every node type
  memcpy(&out[2], &tag, 4);
}

bool mcParseDiscoverResp(const uint8_t* p, size_t len, uint32_t tag, int8_t snrUsX4,
                         McDiscovered& out) {
  if (!p || len < 14 || tag == 0) return false;
  if ((p[0] & 0xF0) != 0x90) return false;
  uint32_t got;
  memcpy(&got, &p[2], 4);
  if (got != tag) return false;
  memcpy(out.prefix, &p[6], 8);
  out.type = p[0] & 0x0F;
  out.snrThemX4 = (int8_t)p[1];
  out.snrUsX4 = snrUsX4;
  return true;
}

int mcDiscoverMerge(McDiscovered* list, int count, int cap, const McDiscovered& d) {
  int at = -1;
  for (int i = 0; i < count; i++) {
    if (memcmp(list[i].prefix, d.prefix, 8) == 0) {
      at = i;
      break;
    }
  }
  if (at < 0) {
    if (count >= cap) return count;
    at = count++;
  }
  list[at] = d;
  // One entry moved; bubble it to its place.
  while (at > 0 && list[at - 1].snrUsX4 < list[at].snrUsX4) {
    McDiscovered t = list[at - 1];
    list[at - 1] = list[at];
    list[at] = t;
    at--;
  }
  while (at < count - 1 && list[at + 1].snrUsX4 > list[at].snrUsX4) {
    McDiscovered t = list[at + 1];
    list[at + 1] = list[at];
    list[at] = t;
    at++;
  }
  return count;
}
