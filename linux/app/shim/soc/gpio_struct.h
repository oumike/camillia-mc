// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The ESP32 GPIO register block, read only to save a line's interrupt type
// across light sleep. There are no such registers here: every line reads as
// interrupt-free.
#include <stdint.h>
struct cmc_gpio_pin_reg_t {
    uint32_t int_type;
};
struct cmc_gpio_dev_t {
    cmc_gpio_pin_reg_t pin[64];
};
inline cmc_gpio_dev_t GPIO = {};
