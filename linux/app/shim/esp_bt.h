// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The ESP32 Bluetooth controller. The OS owns Bluetooth here, so the app's
// controller is never up.
typedef enum {
    ESP_BT_CONTROLLER_STATUS_IDLE = 0,
    ESP_BT_CONTROLLER_STATUS_INITED,
    ESP_BT_CONTROLLER_STATUS_ENABLED,
    ESP_BT_CONTROLLER_STATUS_NUM,
} esp_bt_controller_status_t;
static inline esp_bt_controller_status_t esp_bt_controller_get_status(void) {
    return ESP_BT_CONTROLLER_STATUS_IDLE;
}
