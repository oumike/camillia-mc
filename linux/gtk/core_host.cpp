// SPDX-License-Identifier: GPL-3.0-or-later
// The core thread behind core_host.h: main_lvgl.cpp's setup() and loop()
// without the LVGL UI. Compiled with the firmware sources, against the Arduino
// shims. The arrangement is camillia-mt's linux/gtk/core_host.cpp.
#include <Arduino.h>
#include <WiFi.h>

#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

#include "app/czero_app.h"
#include "battery_util.h"
#include "config_store.h"
#include "core_thread.h"
#include "global/gc_chat.h"
#include "gps.h"
#include "map_math.h"
#include "mc/mc_companion.h"
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"
#include "storage.h"

void linuxAppFlushBeforeExit();   // app/app_exit_linux.cpp

namespace {

std::mutex                        s_mu;
std::condition_variable           s_cv;
std::vector<corehost::CoreEvent>  s_events;
std::deque<std::function<void()>> s_posted;
std::function<void()>             s_wake;
// Set from the first event after a takeEvents() until the next one, so a burst
// of events wakes the GTK main loop once.
std::atomic<bool>                 s_wakePending{false};

// serviceGpsPosition() (src/ui/16_map.inc).
void serviceGps(uint32_t now) {
    static constexpr uint32_t kPushMs = 5000;
    static uint32_t pushed = 0;
    gpsLoop();
    if (pushed && (uint32_t)(now - pushed) < kPushMs) return;
    pushed = now ? now : 1;
    if (!gpsHasFix() || (gpsLatI() == 0 && gpsLonI() == 0)) return;
    the_mesh.setSelfPosition(gpsLatI() / 10, gpsLonI() / 10);
}

void coreMain() {
    // Signals are the GTK main loop's (main_gtk.cpp), and threads the core
    // starts inherit this mask.
    sigset_t sigs;
    sigemptyset(&sigs);
    sigaddset(&sigs, SIGINT);
    sigaddset(&sigs, SIGTERM);
    sigaddset(&sigs, SIGHUP);
    pthread_sigmask(SIG_BLOCK, &sigs, nullptr);

    // main_lvgl.cpp's order.
    corehost::push(corehost::BootStep{"Loading settings"});
    sdBegin();
    loadConfigFromPrefs();
    applyLoadedConfigInvariants();
    uiCustomThemesLoad();
    corehost::push(settingsstore::theme());
    // The system's time zone, as every other app shows.
    unsetenv("TZ");
    tzset();
    batterySetCalibrationTrim((int)s_cfg.battCalTrim);
    batteryInitAdc();
    corehost::push(corehost::BootStep{"Starting the radio"});
    s_radioReady = mcTargetInit();
    if (s_radioReady) {
        fast_rng.begin(radio_driver.getRngSeed());
        the_mesh.begin();
        gcBegin();
        mcCompanionBegin(the_mesh);
    }
    // The system's receiver: there is no switch for it here.
    gpsSetEnabled(true);
    // The Wi-Fi shim reports the system's connection only in station mode.
    WiFi.mode(WIFI_STA);

    corehost::Started started;
    char name[40] = "";
    if (s_radioReady) the_mesh.nodeName(name, sizeof name);
    started.self = name;
    started.radioReady = s_radioReady;
    corehost::push(std::move(started));

    for (;;) {
        std::deque<std::function<void()>> posted;
        {
            std::unique_lock<std::mutex> lock(s_mu);
            // The LVGL app's loop() paces itself the same; posted work cuts
            // the wait short.
            s_cv.wait_for(lock, std::chrono::milliseconds(5), [] { return !s_posted.empty(); });
            posted.swap(s_posted);
        }
        // Without a radio there is no mesh behind most of what is asked for.
        for (auto &fn : posted) fn();
        const uint32_t now = millis();
        webhost::service();
        serviceConfigFlush(now);
        if (s_radioReady) {
            the_mesh.loop();
            serviceGps(now);
            McEvent ev;
            for (int i = 0; i < 32 && mcPollEvent(ev); i++) {
                chatstore::event(ev);
                nodestore::event(ev);
            }
            bool arrived = false;
            if (gcService(arrived)) chatstore::dirty();
            if (arrived) chatstore::globalMessage();
            chatstore::service(now);
            nodestore::service(now);
            toolstore::service(now);
        }
        settingsstore::service(now);
        mapstore::service();
    }
}

// What needs the mesh does nothing until it runs: it owns the store these
// read and the radio they send with.
void postMesh(std::function<void()> fn) {
    corehost::post([fn = std::move(fn)] {
        if (s_radioReady) fn();
    });
}

}  // namespace

void corehost::push(CoreEvent ev) {
    {
        std::lock_guard<std::mutex> lock(s_mu);
        s_events.push_back(std::move(ev));
    }
    if (!s_wakePending.exchange(true)) s_wake();
}

void corehost::start(std::function<void()> wake) {
    s_wake = std::move(wake);
    std::thread(coreMain).detach();
}

std::vector<corehost::CoreEvent> corehost::takeEvents() {
    s_wakePending.store(false);
    std::vector<CoreEvent> out;
    std::lock_guard<std::mutex> lock(s_mu);
    out.swap(s_events);
    return out;
}

void corehost::post(std::function<void()> fn) {
    {
        std::lock_guard<std::mutex> lock(s_mu);
        s_posted.push_back(std::move(fn));
    }
    s_cv.notify_one();
}

uint64_t corehost::nodeOf(const uint8_t *prefix) {
    uint64_t id = 0;
    for (int i = 0; i < 6; i++) id = id << 8 | prefix[i];
    return id;
}

void corehost::prefixOf(uint64_t node, uint8_t out[6]) {
    for (int i = 5; i >= 0; i--, node >>= 8) out[i] = (uint8_t)node;
}

McThreadKey corehost::keyOf(const ConversationId &conv) {
    if (!conv.direct) return McMesh::channelKey((uint8_t)conv.id);
    uint8_t prefix[6];
    prefixOf(conv.id, prefix);
    return McMesh::dmKey(prefix);
}

std::string corehost::clockText(uint32_t epoch) {
    if (epoch < (uint32_t)kClockSetEpoch) return {};
    const time_t t = (time_t)epoch;
    struct tm lt;
    localtime_r(&t, &lt);
    char buf[16];
    strftime(buf, sizeof buf, s_cfg.clockFormat == CLOCK_FORMAT_12H ? "%-I:%M %p" : "%H:%M", &lt);
    return buf;
}

void corehost::setView(ConversationId conv, bool visible) {
    postMesh([conv, visible] { chatstore::setView(conv, visible); });
}

void corehost::send(SendRequest req) {
    post([req = std::move(req)] {
        if (s_radioReady) chatstore::send(req);
        else push(SendResult{req.id, req.conv, "The radio is not running, so nothing can be sent."});
    });
}

void corehost::openDirect(uint64_t node) {
    postMesh([node] { chatstore::openDirect(node); });
}

void corehost::sendAdvert(bool flood) {
    postMesh([flood] {
        if (!the_mesh.sendAdvert(flood)) note("The radio could not send the advert.", true);
        else note(flood ? "Advert sent across the mesh." : "Advert sent to nodes in direct range.");
    });
}

void corehost::setFavorite(uint64_t node, bool favorite) {
    postMesh([node, favorite] {
        uint8_t p[6];
        prefixOf(node, p);
        the_mesh.setFavourite(p, favorite);
        nodestore::dirty();
        chatstore::dirty();
    });
}

void corehost::resetPath(uint64_t node) {
    postMesh([node] {
        uint8_t p[6];
        prefixOf(node, p);
        if (the_mesh.resetPath(p)) note("Path reset. The next message floods and learns a new one.");
        else note("The path could not be reset.", true);
        nodestore::dirty();
    });
}

void corehost::deleteContact(uint64_t node) {
    postMesh([node] {
        uint8_t p[6];
        prefixOf(node, p);
        if (!the_mesh.deleteContact(p)) note("The contact could not be deleted.", true);
        nodestore::dirty();
        chatstore::dirty();
    });
}

void corehost::addHeard(uint64_t node) {
    postMesh([node] {
        uint8_t p[6];
        prefixOf(node, p);
        if (!the_mesh.addHeard(p)) note("The node could not be added: the contact list may be full.", true);
        nodestore::dirty();
    });
}

void corehost::setTelemetry(uint64_t node, Telemetry what, bool allowed) {
    postMesh([node, what, allowed] {
        uint8_t p[6];
        prefixOf(node, p);
        ContactInfo ci;
        if (!the_mesh.contactByPrefix(p, ci)) return;
        // Contact flags bits 1..3 (src/ui/15_contacts.inc).
        const uint8_t bit = (uint8_t)(what == Telemetry::Battery    ? MC_TELEM_PERM_BASE << 1
                                      : what == Telemetry::Location ? MC_TELEM_PERM_LOC << 1
                                                                    : MC_TELEM_PERM_ENV << 1);
        the_mesh.setContactFlags(p, (uint8_t)(allowed ? ci.flags | bit : ci.flags & ~bit));
        nodestore::dirty();
    });
}

void corehost::openServer(uint64_t node) {
    postMesh([node] { nodestore::openServer(node); });
}

void corehost::login(uint64_t node, std::string password) {
    postMesh([node, password = std::move(password)] { nodestore::login(node, password); });
}

void corehost::refreshServer(uint64_t node) {
    postMesh([node] { nodestore::refreshServer(node); });
}

void corehost::sendCommand(uint64_t node, std::string line) {
    postMesh([node, line = std::move(line)] { nodestore::sendCommand(node, line); });
}

void corehost::setSetting(SettingChange change) {
    post([change = std::move(change)] { settingsstore::set(change); });
}

void corehost::saveChannel(ChannelSetting channel) {
    postMesh([channel = std::move(channel)] { settingsstore::saveChannel(channel); });
}

void corehost::deleteChannel(int slot) {
    postMesh([slot] { settingsstore::deleteChannel(slot); });
}

uint32_t corehost::mapTiles(std::vector<MapTileKey> tiles) {
    static std::atomic<uint32_t> s_requests{0};
    const uint32_t token = ++s_requests;
    post([tiles = std::move(tiles), token]() mutable { mapstore::request(token, std::move(tiles)); });
    return token;
}

void corehost::cancelMapTiles(uint32_t token) {
    post([token] { mapstore::cancel(token); });
}

void corehost::openTools() {
    postMesh([] { toolstore::open(); });
}

void corehost::closeTools() {
    postMesh([] { toolstore::close(); });
}

void corehost::clearLive() {
    postMesh([] { toolstore::clearLive(); });
}

void corehost::discover() {
    postMesh([] { toolstore::discover(); });
}

void corehost::quit() {
    post([] { czeroExit(0); });
}

// For quit() and esp_deep_sleep_start() (app/esp_linux.cpp). Unlike the LVGL
// app's (app/main_linux.cpp), it leaves the backlight alone: on the desktop it
// is not the app's.
void czeroExit(int code) {
    if (s_radioReady) linuxAppFlushBeforeExit();
    else flushPersistentState();
    fflush(stdout);
    fflush(stderr);
    // Not exit(): the GTK main loop and the core's own threads are still
    // running, and static destructors would pull objects out from under them.
    _exit(code);
}
