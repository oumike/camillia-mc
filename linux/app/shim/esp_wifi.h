// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The ESP-IDF Wi-Fi driver's config, read only for a diagnostic. NetworkManager
// holds the credentials here (app/net_linux.cpp), so the driver config is empty.
#include <stdint.h>
#include <string.h>
#include "esp_idf_linux.h"
#include "rom/crc.h"
typedef enum { WIFI_IF_STA = 0, WIFI_IF_AP = 1 } wifi_interface_t;
typedef struct {
    uint8_t ssid[32];
    uint8_t password[64];
    struct { int authmode; } threshold;
    struct { bool capable; bool required; } pmf_cfg;
} wifi_sta_config_t;
typedef union {
    wifi_sta_config_t sta;
} wifi_config_t;
static inline esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t *conf) {
    if (conf) memset(conf, 0, sizeof *conf);
    return ESP_OK;
}
