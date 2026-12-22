// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The ESP32 legacy I2S driver, which the T-Deck's speaker uses. The
// CardputerZero has no I2S codec for the app: installing the driver fails, so
// the firmware treats the speaker as absent.
#include <stddef.h>
#include <stdint.h>
#include "../esp_idf_linux.h"
typedef enum { I2S_NUM_0 = 0, I2S_NUM_1 = 1 } i2s_port_t;
typedef enum { I2S_MODE_MASTER = 1, I2S_MODE_SLAVE = 2, I2S_MODE_TX = 4, I2S_MODE_RX = 8 } i2s_mode_t;
typedef enum { I2S_BITS_PER_SAMPLE_8BIT = 8, I2S_BITS_PER_SAMPLE_16BIT = 16,
               I2S_BITS_PER_SAMPLE_24BIT = 24, I2S_BITS_PER_SAMPLE_32BIT = 32 } i2s_bits_per_sample_t;
typedef enum { I2S_CHANNEL_MONO = 1, I2S_CHANNEL_STEREO = 2 } i2s_channel_t;
typedef enum { I2S_CHANNEL_FMT_RIGHT_LEFT, I2S_CHANNEL_FMT_ALL_RIGHT, I2S_CHANNEL_FMT_ALL_LEFT,
               I2S_CHANNEL_FMT_ONLY_RIGHT, I2S_CHANNEL_FMT_ONLY_LEFT } i2s_channel_fmt_t;
typedef enum { I2S_COMM_FORMAT_STAND_I2S = 1, I2S_COMM_FORMAT_STAND_MSB = 2,
               I2S_COMM_FORMAT_I2S = 1, I2S_COMM_FORMAT_I2S_MSB = 2 } i2s_comm_format_t;
typedef enum { I2S_MCLK_MULTIPLE_DEFAULT = 0, I2S_MCLK_MULTIPLE_256 = 256 } i2s_mclk_multiple_t;
#define I2S_PIN_NO_CHANGE (-1)
#define ESP_INTR_FLAG_LEVEL1 (1 << 1)
typedef struct {
    i2s_mode_t mode;
    uint32_t sample_rate;
    i2s_bits_per_sample_t bits_per_sample;
    i2s_channel_fmt_t channel_format;
    i2s_comm_format_t communication_format;
    int intr_alloc_flags;
    int dma_buf_count;
    int dma_buf_len;
    int dma_desc_num;
    int dma_frame_num;
    bool use_apll;
    bool tx_desc_auto_clear;
    int fixed_mclk;
    i2s_mclk_multiple_t mclk_multiple;
    int bits_per_chan;
} i2s_config_t;
typedef struct {
    int mck_io_num;
    int bck_io_num;
    int ws_io_num;
    int data_out_num;
    int data_in_num;
} i2s_pin_config_t;
static inline esp_err_t i2s_driver_install(i2s_port_t, const i2s_config_t *, int, void *) { return ESP_ERR_NOT_SUPPORTED; }
static inline esp_err_t i2s_driver_uninstall(i2s_port_t) { return ESP_OK; }
static inline esp_err_t i2s_set_pin(i2s_port_t, const i2s_pin_config_t *) { return ESP_ERR_NOT_SUPPORTED; }
static inline esp_err_t i2s_set_clk(i2s_port_t, uint32_t, uint32_t, i2s_channel_t) { return ESP_ERR_NOT_SUPPORTED; }
static inline esp_err_t i2s_zero_dma_buffer(i2s_port_t) { return ESP_OK; }
static inline esp_err_t i2s_write(i2s_port_t, const void *, size_t, size_t *written, uint32_t) {
    if (written) *written = 0;
    return ESP_ERR_NOT_SUPPORTED;
}
