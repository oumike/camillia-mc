// SPDX-License-Identifier: GPL-3.0-or-later
// Temporary spike entry point (plan 1, Task 2): proves meshcomod links and the
// radio comes up. Replaced by main_lvgl.cpp in Task 5.
#include <Arduino.h>
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"

void setup() {
  Serial.begin(115200);
  delay(1500);
  if (!mcTargetInit()) {
    Serial.println("MC: radio FAILED");
    return;
  }
  fast_rng.begin(radio_driver.getRngSeed());
  the_mesh.begin();
  const uint8_t* pk = the_mesh.identity().pub_key;
  Serial.printf("MC: radio ok, pubkey %02x%02x%02x%02x\n", pk[0], pk[1], pk[2], pk[3]);
}

void loop() { the_mesh.loop(); }
