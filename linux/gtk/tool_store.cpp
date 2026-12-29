// SPDX-License-Identifier: GPL-3.0-or-later
// camillia-mc-gtk's Tools, on the core thread (core_thread.h): the charts'
// samples, taken whether or not the window is open (toolsSampleTick() in
// src/ui/32_tools.inc), the packets the radio hears and Discovery.
#include <Arduino.h>

#include <time.h>

#include <deque>

#include "core_thread.h"
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"
#include "web_config.h"

namespace {

constexpr uint32_t kUtilMs = 10000;
constexpr uint32_t kPollMs = 1000;
constexpr uint32_t kShowMs = 500;
constexpr uint32_t kListenMs = 12000;   // kDiscoveryListenMs

std::deque<float> s_hist[WEBCFG_CHART_COUNT];
bool     s_open = false;
uint32_t s_shownAt = 0;
bool     s_scanned = false, s_scanFailed = false;
uint32_t s_scanAt = 0;

void add(int which, float v) {
    s_hist[which].push_back(v);
    if (s_hist[which].size() > corehost::ToolsState::kSamples) s_hist[which].pop_front();
}

void sample(uint32_t now) {
    static bool primed = false;
    static uint32_t utilAt = 0, pollAt = 0, prevTx = 0, prevRx = 0, prevRecv = 0;
    if (primed && now - pollAt < kPollMs) return;
    pollAt = now;
    McRadioStats st;
    the_mesh.radioStats(st);
    if (!primed) {
        primed = true;
        utilAt = now;
        prevTx = st.txAirMs;
        prevRx = st.rxAirMs;
        prevRecv = st.pktsRecv;
        return;
    }
    if (st.pktsRecv != prevRecv) {
        prevRecv = st.pktsRecv;
        add(WEBCFG_CHART_SNR, st.lastSnr);
        add(WEBCFG_CHART_RSSI, st.lastRssi);
    }
    const uint32_t dt = now - utilAt;
    if (dt < kUtilMs) return;
    add(WEBCFG_CHART_CHUTIL, mcAirPct(prevRx + prevTx, st.rxAirMs + st.txAirMs, dt));
    add(WEBCFG_CHART_AIRTX, mcAirPct(prevTx, st.txAirMs, dt));
    prevTx = st.txAirMs;
    prevRx = st.rxAirMs;
    utilAt = now;
}

const char *typeName(uint8_t type) {
    switch (type) {
    case PAYLOAD_TYPE_REQ:       return "Request";
    case PAYLOAD_TYPE_RESPONSE:  return "Response";
    case PAYLOAD_TYPE_TXT_MSG:   return "Message";
    case PAYLOAD_TYPE_ACK:       return "ACK";
    case PAYLOAD_TYPE_ADVERT:    return "Advert";
    case PAYLOAD_TYPE_GRP_TXT:   return "Channel message";
    case PAYLOAD_TYPE_GRP_DATA:  return "Channel data";
    case PAYLOAD_TYPE_ANON_REQ:  return "Login";
    case PAYLOAD_TYPE_PATH:      return "Path";
    case PAYLOAD_TYPE_TRACE:     return "Trace";
    case PAYLOAD_TYPE_MULTIPART: return "Multipart";
    case PAYLOAD_TYPE_CONTROL:   return "Control";
    default:                     return "Other";
    }
}

void show(uint32_t now) {
    corehost::ToolsState t;
    const auto copy = [](int which) { return std::vector<float>(s_hist[which].begin(), s_hist[which].end()); };
    t.chUtil = copy(WEBCFG_CHART_CHUTIL);
    t.airTx = copy(WEBCFG_CHART_AIRTX);
    t.snr = copy(WEBCFG_CHART_SNR);
    t.rssi = copy(WEBCFG_CHART_RSSI);
    McRadioStats st;
    the_mesh.radioStats(st);
    char text[240];
    snprintf(text, sizeof text,
             "Noise floor %d dBm, last packet %.0f dBm / %.1f dB\n"
             "Packets: %lu received, %lu sent, %lu errors\n"
             "Flood: %lu received, %lu sent. Direct: %lu received, %lu sent",
             (int)st.noiseFloor, (double)st.lastRssi, (double)st.lastSnr, (unsigned long)st.pktsRecv,
             (unsigned long)st.pktsSent, (unsigned long)st.recvErrors, (unsigned long)st.recvFlood,
             (unsigned long)st.sentFlood, (unsigned long)st.recvDirect, (unsigned long)st.sentDirect);
    t.radio = text;

    t.liveSeq = the_mesh.liveSeq();
    McLivePkt p;
    const int n = the_mesh.liveCount();
    const time_t wall = time(nullptr);
    for (int i = 0; i < n && the_mesh.liveAt(i, p); i++) {
        corehost::ToolsState::Packet out;
        const time_t at = wall - (time_t)((now - p.ms) / 1000);
        struct tm lt;
        localtime_r(&at, &lt);
        char clock[16];
        strftime(clock, sizeof clock, "%H:%M:%S", &lt);
        out.clock = clock;
        out.kind = p.type;
        out.type = typeName(p.type);
        out.who = std::string(p.who, strnlen(p.who, sizeof p.who));
        out.flood = p.flood;
        out.hops = p.hops;
        out.rssi = p.rssi;
        out.bytes = p.len;
        out.snr = p.snrX4 / 4.0f;
        t.live.push_back(std::move(out));
    }

    t.scanned = s_scanned;
    t.scanFailed = s_scanFailed;
    t.scanning = s_scanned && !s_scanFailed && now - s_scanAt < kListenMs;
    McDiscovered d;
    const int found = the_mesh.discoveredCount();
    for (int i = 0; i < found && the_mesh.discoveredAt(i, d); i++) {
        corehost::ToolsState::Found f;
        f.id = corehost::nodeOf(d.prefix);
        ContactInfo ci;
        f.contact = the_mesh.contactByPrefix(d.prefix, ci);
        if (f.contact && ci.name[0]) {
            f.name = std::string(ci.name, strnlen(ci.name, sizeof ci.name));
        } else {
            char hex[17];
            for (int k = 0; k < 8; k++) snprintf(hex + 2 * k, 3, "%02x", d.prefix[k]);
            f.name = hex;
        }
        f.type = d.type <= MC_TYPE_SENSOR ? (corehost::NodeType)d.type : corehost::NodeType::Unknown;
        f.snrThem = d.snrThemX4 / 4.0f;
        f.snrUs = d.snrUsX4 / 4.0f;
        t.found.push_back(std::move(f));
    }
    corehost::push(std::move(t));
}

}  // namespace

int toolstore::samples(int which, float *out, int cap) {
    if (which < 0 || which >= WEBCFG_CHART_COUNT || !out || cap <= 0) return 0;
    const auto &h = s_hist[which];
    const int n = std::min<int>(cap, (int)h.size());
    for (int i = 0; i < n; i++) out[i] = h[h.size() - n + i];
    return n;
}

bool toolstore::last(int which, float &out) {
    if (s_hist[which].empty()) return false;
    out = s_hist[which].back();
    return true;
}

void toolstore::open() {
    s_open = true;
    s_shownAt = 0;
    show(millis());
}

void toolstore::close() {
    s_open = false;
}

void toolstore::clearLive() {
    the_mesh.liveClear();
    if (s_open) show(millis());
}

void toolstore::discover() {
    s_scanFailed = !the_mesh.startDiscovery();
    s_scanned = true;
    s_scanAt = millis();
    if (s_open) show(s_scanAt);
}

void toolstore::service(uint32_t now) {
    sample(now);
    if (!s_open || now - s_shownAt < kShowMs) return;
    s_shownAt = now;
    show(now);
}
