// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The ESP32-S3's USB Serial/JTAG controller. Serial here is stdout, which
// needs no re-arming.
#include <stdint.h>
#define USB_SERIAL_JTAG_INTR_SERIAL_IN_EMPTY (1u << 3)
static inline void usb_serial_jtag_ll_ena_intr_mask(uint32_t) {}
static inline void usb_serial_jtag_ll_txfifo_flush(void) {}
