// SPDX-License-Identifier: GPL-3.0-or-later
#include "mc/mc_events.h"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

static QueueHandle_t queue() {
  static QueueHandle_t q = xQueueCreate(32, sizeof(McEvent));
  return q;
}

bool mcPostEvent(const McEvent& ev) {
  QueueHandle_t q = queue();
  return q && xQueueSend(q, &ev, 0) == pdTRUE;
}

bool mcPollEvent(McEvent& out) {
  QueueHandle_t q = queue();
  return q && xQueueReceive(q, &out, 0) == pdTRUE;
}
