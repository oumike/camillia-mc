// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt's mqtt_bridge.cpp (same author, GPL-3.0).
#include "global/gc_client.h"

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include <atomic>

namespace {

constexpr uint32_t kMinBackoffMs = 2000;
constexpr uint32_t kMaxBackoffMs = 60000;
constexpr uint32_t kTcpTimeoutMs = 3000;
constexpr uint16_t kMqttTimeoutSecs = 3;
constexpr uint16_t kMqttBuffer = 512;
constexpr uint32_t kTaskStack = 6144;

struct Config {
  bool run;
  uint32_t node;
  char name[kGcNameMax + 1];
};
struct Outgoing {
  uint32_t id;
  uint32_t react_to;
  char text[kGcSendCap + 1];
};

SemaphoreHandle_t s_lock = nullptr;  // guards s_config
Config s_config = {};
std::atomic<uint32_t> s_generation{0};  // bumped on each change of s_config
std::atomic<bool> s_connected{false};
QueueHandle_t s_in = nullptr;
QueueHandle_t s_out = nullptr;
TaskHandle_t s_task = nullptr;

// From here to the end of the namespace: the task's own.
WiFiClient s_tcp;
PubSubClient s_mqtt;
Config s_active = {};
uint8_t s_envelope[kGcEnvelopeMax];

void onMessage(char*, uint8_t* payload, unsigned int len) {
  static GcIncoming in;
  if (gcDecode(payload, len, s_active.node, in)) {
    xQueueSend(s_in, &in, 0);  // full: loop() is far behind, drop
  }
}

bool publish(size_t len) {
  char topic[kGcTopicMax];
  return len && gcPublishTopic(topic, sizeof topic, s_active.node) &&
         s_mqtt.publish(topic, s_envelope, len);
}

bool connectNow() {
  IPAddress ip;
  if (WiFi.hostByName(kGcHost, ip) != 1 || (uint32_t)ip == 0) return false;
  s_mqtt.setServer(ip, kGcPort);
  // "-g" as camillia-mt: a broker drops the older of two sessions with one ID.
  char id[16], topic[kGcTopicMax];
  snprintf(id, sizeof id, "!%08lx-g", (unsigned long)s_active.node);
  if (!s_mqtt.connect(id, kGcUser, kGcPass)) return false;
  if (gcSubscribeTopic(topic, sizeof topic) && s_mqtt.subscribe(topic)) return true;
  s_mqtt.disconnect();
  return false;
}

void clientTask(void*) {
  s_mqtt.setClient(s_tcp);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  s_tcp.setConnectionTimeout(kTcpTimeoutMs);
#else
  s_tcp.setTimeout((kTcpTimeoutMs + 999) / 1000);
#endif
  s_mqtt.setSocketTimeout(kMqttTimeoutSecs);
  s_mqtt.setBufferSize(kMqttBuffer);
  s_mqtt.setCallback(onMessage);

  uint32_t seen = 0, backoff = 0, attempt_ms = 0, announced_ms = 0;
  bool announce = false, announced = false;
  static Outgoing out;
  for (;;) {
    const uint32_t gen = s_generation.load(std::memory_order_acquire);
    if (gen != seen) {
      seen = gen;
      const uint32_t old_node = s_active.node;
      xSemaphoreTake(s_lock, portMAX_DELAY);
      s_active = s_config;
      xSemaphoreGive(s_lock);
      if (!s_active.run || s_active.node != old_node) {
        if (s_mqtt.connected()) s_mqtt.disconnect();
        backoff = 0;
      }
      announce = true;  // the name may be what changed
    }

    const bool may_run = s_active.run && WiFi.status() == WL_CONNECTED;
    if (!may_run) {
      if (s_mqtt.connected()) s_mqtt.disconnect();
      s_connected.store(false);
      if (!s_active.run) xQueueReset(s_out);
      backoff = 0;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (!s_mqtt.connected()) {
      s_connected.store(false);
      if (backoff && (uint32_t)(millis() - attempt_ms) < backoff) {
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      const bool ok = connectNow();
      attempt_ms = millis();
      if (!ok) {
        backoff = backoff ? min(backoff * 2, kMaxBackoffMs) : kMinBackoffMs;
        Serial.printf("[global] no connection (state %d), next try in %lus\n", s_mqtt.state(),
                      (unsigned long)(backoff / 1000));
        continue;
      }
      Serial.println("[global] connected");
      // Not zero: a broker that accepts and then drops us must not be retried
      // in a tight loop.
      backoff = kMinBackoffMs;
      announce = true;
      s_connected.store(true);
    }

    s_mqtt.loop();
    if (gcAnnounceDue(announce, announced, millis(), announced_ms) &&
        publish(gcEncodeName(s_active.node, esp_random(), s_active.name, s_envelope,
                             sizeof s_envelope))) {
      announce = false;
      announced = true;
      announced_ms = millis();
    }
    // Taken off the queue only once sent, so a dropped connection keeps it.
    if (xQueuePeek(s_out, &out, pdMS_TO_TICKS(50)) == pdTRUE) {
      const size_t n =
          gcEncodeText(s_active.node, out.id, out.text, s_envelope, sizeof s_envelope,
                       out.react_to);
      if (!n || publish(n)) {
        xQueueReceive(s_out, &out, 0);
      } else {
        vTaskDelay(pdMS_TO_TICKS(200));
      }
    }
  }
}

bool ensureTask() {
  if (s_task) return true;
  if (!s_lock) s_lock = xSemaphoreCreateMutex();
  if (!s_in) s_in = xQueueCreate(8, sizeof(GcIncoming));
  if (!s_out) s_out = xQueueCreate(4, sizeof(Outgoing));
  if (!s_lock || !s_in || !s_out) return false;
  return xTaskCreatePinnedToCore(clientTask, "global", kTaskStack, nullptr, 1, &s_task, 0) ==
         pdPASS;
}

}  // namespace

void gcClientConfigure(bool run, uint32_t node, const char* name) {
  if (!s_task && !run) return;
  Config c = {};
  c.run = run && node != 0;
  c.node = node;
  strlcpy(c.name, name ? name : "", sizeof c.name);
  // Only loop() writes s_config, so it may compare without the lock.
  if (s_task && !memcmp(&c, &s_config, sizeof c)) return;
  if (!ensureTask()) {
    static bool said = false;
    if (!said) Serial.println("[global] not enough memory to start");
    said = true;
    return;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_config = c;
  xSemaphoreGive(s_lock);
  s_generation.fetch_add(1, std::memory_order_release);
}

bool gcClientConnected() { return s_connected.load(); }

bool gcClientSend(uint32_t id, const char* text, uint32_t react_to) {
  if (!gcClientConnected() || !text || !text[0] || strlen(text) > kGcSendCap) return false;
  Outgoing o = {};
  o.id = id;
  o.react_to = react_to;
  strlcpy(o.text, text, sizeof o.text);
  return xQueueSend(s_out, &o, 0) == pdTRUE;
}

bool gcClientPoll(GcIncoming& out) {
  return s_in && xQueueReceive(s_in, &out, 0) == pdTRUE;
}
