// SPDX-License-Identifier: GPL-3.0-or-later
// Pure logic behind the Tools screens (no Arduino, no meshcomod), so the host
// tests run the same rules as the device: airtime percentages and the stock
// node-discover reply.
#pragma once

#include <stddef.h>
#include <stdint.h>

// A discover reply, as stock companion firmware reads one.
struct McDiscovered {
  uint8_t prefix[8];   // the responder's public key prefix
  uint8_t type;        // ADV_TYPE_* (low nibble of payload[0])
  int8_t snrThemX4;    // SNR they heard our request at, x4
  int8_t snrUsX4;      // SNR we heard their reply at, x4
};

// The share of dtMs that the airtime counter grew by, 0..100. Zero when no
// time passed or the counter went backwards (a radio reset).
float mcAirPct(uint32_t prevMs, uint32_t curMs, uint32_t dtMs);

// The discover request: CTL_TYPE_NODE_DISCOVER_REQ | prefix-only, filter (all
// types), then the tag.
static constexpr size_t kMcDiscoverReqLen = 6;
void mcBuildDiscoverReq(uint32_t tag, uint8_t out[kMcDiscoverReqLen]);

// Parses a control-data payload as a reply to the request tagged tag (0 =
// none pending). False for anything else.
bool mcParseDiscoverResp(const uint8_t* p, size_t len, uint32_t tag, int8_t snrUsX4,
                         McDiscovered& out);

// Adds d to list, or updates the entry with its prefix. Kept strongest first
// (snrUsX4); a full list drops a new node. Returns the new count.
int mcDiscoverMerge(McDiscovered* list, int count, int cap, const McDiscovered& d);
