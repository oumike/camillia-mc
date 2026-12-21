// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh src/ui-touch/RepeaterAdminProto.h (GPL-3.0,
// ALLFATHER-BV/wadamesh).
#include "mc/mc_admin_proto.h"

#include <stdio.h>
#include <string.h>

static uint16_t rdU16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static int16_t rdI16(const uint8_t* p) { return (int16_t)rdU16(p); }
static uint32_t rdU32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool mcParseServerStatus(const uint8_t* d, size_t len, bool is_room, McServerStatus& s) {
  memset(&s, 0, sizeof s);
  if (!d || len < 48) return false;
  s.batt_mv = rdU16(d + 0);
  s.queue_len = rdU16(d + 2);
  s.noise_floor = rdI16(d + 4);
  s.last_rssi = rdI16(d + 6);
  s.recv = rdU32(d + 8);
  s.sent = rdU32(d + 12);
  s.air_secs = rdU32(d + 16);
  s.uptime_secs = rdU32(d + 20);
  s.sent_flood = rdU32(d + 24);
  s.sent_direct = rdU32(d + 28);
  s.recv_flood = rdU32(d + 32);
  s.recv_direct = rdU32(d + 36);
  s.err_events = rdU16(d + 40);
  s.last_snr_q4 = rdI16(d + 42);
  s.direct_dups = rdU16(d + 44);
  s.flood_dups = rdU16(d + 46);
  if (is_room) {
    if (len >= 52) {
      s.has_posts = true;
      s.posted = rdU16(d + 48);
      s.post_push = rdU16(d + 50);
    }
  } else if (len >= 56) {
    s.has_rx = true;
    s.rx_air_secs = rdU32(d + 48);
    s.recv_errors = rdU32(d + 52);
  }
  return true;
}

uint8_t mcBuildNeighboursReq(uint8_t* out, uint8_t count, uint16_t offset, uint8_t prefix_len,
                             uint32_t nonce) {
  out[0] = MC_REQ_GET_NEIGHBOURS;
  out[1] = 0;  // request version
  out[2] = count;
  out[3] = (uint8_t)(offset & 0xFF);
  out[4] = (uint8_t)(offset >> 8);
  out[5] = 0;  // newest first
  out[6] = prefix_len;
  memcpy(out + 7, &nonce, 4);
  return 11;
}

int mcParseNeighbours(const uint8_t* d, size_t len, uint8_t prefix_len, McNeighbour* out,
                      int max_out, uint16_t* total) {
  if (total) *total = 0;
  if (!d || len < 4 || prefix_len == 0 || prefix_len > 8) return -1;
  if (total) *total = rdU16(d);
  const int n = rdU16(d + 2);
  const size_t entry = (size_t)prefix_len + 5;
  int got = 0;
  size_t o = 4;
  for (int i = 0; i < n && o + entry <= len && got < max_out; ++i, o += entry) {
    McNeighbour& nb = out[got++];
    memset(&nb, 0, sizeof nb);
    memcpy(nb.prefix, d + o, prefix_len);
    nb.heard_ago = rdU32(d + o + prefix_len);
    nb.snr_q4 = (int8_t)d[o + prefix_len + 4];
  }
  return got;
}

void mcFormatDuration(uint32_t s, char* out, size_t cap) {
  if (s >= 86400u) {
    snprintf(out, cap, "%lud %luh", (unsigned long)(s / 86400u), (unsigned long)((s % 86400u) / 3600u));
  } else if (s >= 3600u) {
    snprintf(out, cap, "%luh %lum", (unsigned long)(s / 3600u), (unsigned long)((s % 3600u) / 60u));
  } else if (s >= 60u) {
    snprintf(out, cap, "%lum", (unsigned long)(s / 60u));
  } else {
    snprintf(out, cap, "%lus", (unsigned long)s);
  }
}

void mcFormatSnrQ4(int q4, char* out, size_t cap) {
  static const char* const kFrac[4] = {"", ".25", ".5", ".75"};
  const unsigned a = (unsigned)(q4 < 0 ? -q4 : q4);
  snprintf(out, cap, "%s%u%s", q4 < 0 ? "-" : "", a / 4, kFrac[a % 4]);
}

void mcFormatServerStatus(const McServerStatus& s, char* out, size_t cap) {
  char up[16], tx_air[16], rx_air[16], snr[12];
  mcFormatDuration(s.uptime_secs, up, sizeof up);
  mcFormatDuration(s.air_secs, tx_air, sizeof tx_air);
  mcFormatDuration(s.rx_air_secs, rx_air, sizeof rx_air);
  mcFormatSnrQ4(s.last_snr_q4, snr, sizeof snr);
  char extra[48] = "";
  if (s.has_posts) {
    snprintf(extra, sizeof extra, "\nPosts %u, pushed %u", (unsigned)s.posted, (unsigned)s.post_push);
  } else if (s.has_rx) {
    snprintf(extra, sizeof extra, "\nRx errors %lu", (unsigned long)s.recv_errors);
  }
  snprintf(out, cap,
           "Battery %u.%02u V\n"
           "Uptime %s\n"
           "Noise floor %d dBm\n"
           "Last RSSI %d dBm, SNR %s dB\n"
           "Received %lu (flood %lu, direct %lu)\n"
           "Sent %lu (flood %lu, direct %lu)\n"
           "Airtime tx %s%s%s\n"
           "Queue %u, dups %u/%u%s",
           (unsigned)(s.batt_mv / 1000), (unsigned)((s.batt_mv % 1000) / 10), up, (int)s.noise_floor,
           (int)s.last_rssi, snr, (unsigned long)s.recv, (unsigned long)s.recv_flood,
           (unsigned long)s.recv_direct, (unsigned long)s.sent, (unsigned long)s.sent_flood,
           (unsigned long)s.sent_direct, tx_air, s.has_rx ? ", rx " : "", s.has_rx ? rx_air : "",
           (unsigned)s.queue_len, (unsigned)s.direct_dups, (unsigned)s.flood_dups, extra);
}
