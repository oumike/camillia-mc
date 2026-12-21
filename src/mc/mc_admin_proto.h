// SPDX-License-Identifier: GPL-3.0-or-later
// Repeater and room-server request formats, with no Arduino or meshcomod
// dependency (host-tested). Adapted from wadamesh
// src/ui-touch/RepeaterAdminProto.h (GPL-3.0, ALLFATHER-BV/wadamesh); the
// layouts are MeshCore's simple_repeater / simple_room_server handleRequest().
#pragma once

#include <stddef.h>
#include <stdint.h>

// Which server request a McMesh reply answers.
enum class McReq : uint8_t { None = 0, Status = 1, Neighbours = 2 };

// First payload byte of a PAYLOAD_TYPE_REQ.
enum : uint8_t { MC_REQ_GET_STATUS = 0x01, MC_REQ_GET_NEIGHBOURS = 0x06 };

// GET_STATUS reply, after the 4-byte reflected tag. Both servers send the
// same first 48 bytes; a repeater adds rx airtime and receive errors (56
// bytes), a room server its post counters (52 bytes).
struct McServerStatus {
  uint16_t batt_mv;
  uint16_t queue_len;
  int16_t noise_floor;
  int16_t last_rssi;
  uint32_t recv, sent;
  uint32_t air_secs, uptime_secs;
  uint32_t sent_flood, sent_direct, recv_flood, recv_direct;
  uint16_t err_events;
  int16_t last_snr_q4;
  uint16_t direct_dups, flood_dups;
  bool has_rx;  // repeater extras
  uint32_t rx_air_secs, recv_errors;
  bool has_posts;  // room server extras
  uint16_t posted, post_push;
};

// False (and s zeroed) when the reply is shorter than the common 48 bytes.
bool mcParseServerStatus(const uint8_t* d, size_t len, bool is_room, McServerStatus& s);

// GET_NEIGHBOURS request, version 0, newest first: count, offset, order,
// key-prefix length, then 4 bytes so two identical requests hash apart.
// Writes 11 bytes to out and returns 11.
uint8_t mcBuildNeighboursReq(uint8_t* out, uint8_t count, uint16_t offset, uint8_t prefix_len,
                             uint32_t nonce);

// Reply: u16 total, u16 entries here, then per entry prefix_len key bytes,
// u32 seconds since heard, i8 SNR x4. Returns entries parsed (stops at a
// short entry or max_out), -1 for a bad prefix_len or a reply under 4 bytes.
struct McNeighbour {
  uint8_t prefix[8];
  uint32_t heard_ago;
  int8_t snr_q4;
};
int mcParseNeighbours(const uint8_t* d, size_t len, uint8_t prefix_len, McNeighbour* out,
                      int max_out, uint16_t* total);

// Seconds as "3d 4h", "5h 12m", "7m" or "42s".
void mcFormatDuration(uint32_t secs, char* out, size_t cap);
// A SNR in quarter dB as "6.25" / "-7.5" / "0".
void mcFormatSnrQ4(int snr_q4, char* out, size_t cap);
// The status as the admin screen shows it, one fact per line.
void mcFormatServerStatus(const McServerStatus& s, char* out, size_t cap);
