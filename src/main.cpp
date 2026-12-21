// SPDX-License-Identifier: GPL-3.0-or-later
// Temporary serial entry point (plan 1, Tasks 2 and 4): proves meshcomod
// links, the radio comes up and McMesh sends and receives. Replaced by the
// LVGL UI in Task 5.
//   c <text>   send <text> on channel 0
//   h          print channel 0's history
//   a          send a flood advert
#include <Arduino.h>
#include "mc/mc_events.h"
#include "mc/mc_mesh.h"
#include "mc/mc_target.h"

static bool radio_ok = false;
static char line[200];
static size_t line_len = 0;

static void printHistory() {
  McThreadKey key = McMesh::channelKey(0);
  int n = the_mesh.msgCount(key);
  for (int i = 0; i < n; i++) {
    McMsg m;
    if (the_mesh.msgAt(key, i, m)) Serial.printf("%s ch0 %s: %s\n", m.outgoing ? "TX" : "RX", m.sender, m.text);
  }
  the_mesh.markRead(key);
}

static void runCommand(const char* cmd) {
  if (cmd[0] == 'c' && cmd[1] == ' ') {
    Serial.println(the_mesh.sendChannelText(0, cmd + 2) ? "TX ch0 ok" : "TX ch0 FAILED");
  } else if (cmd[0] == 'h' && !cmd[1]) {
    printHistory();
  } else if (cmd[0] == 'a' && !cmd[1]) {
    Serial.println(the_mesh.sendAdvert(true) ? "advert sent" : "advert FAILED");
  } else if (cmd[0]) {
    Serial.println("commands: c <text> | h | a");
  }
}

static void pollSerial() {
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\r' || ch == '\n') {
      line[line_len] = '\0';
      runCommand(line);
      line_len = 0;
    } else if (line_len < sizeof line - 1) {
      line[line_len++] = ch;
    }
  }
}

static void printEvents() {
  McEvent ev;
  while (mcPollEvent(ev)) {
    if (ev.type != McEvt::MsgAdded || !ev.key.is_channel || ev.key.channel_idx != 0) continue;
    int n = the_mesh.msgCount(ev.key);
    for (int i = n - 1; i >= 0; i--) {
      McMsg m;
      if (!the_mesh.msgAt(ev.key, i, m) || m.seq != ev.seq) continue;
      if (!m.outgoing) Serial.printf("RX ch0 %s: %s\n", m.sender, m.text);
      break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  if (!mcTargetInit()) {
    Serial.println("MC: radio FAILED");
    return;
  }
  radio_ok = true;
  fast_rng.begin(radio_driver.getRngSeed());
  the_mesh.begin();
  const uint8_t* pk = the_mesh.identity().pub_key;
  char name[32];
  the_mesh.nodeName(name, sizeof name);
  Serial.printf("MC: radio ok, pubkey %02x%02x%02x%02x, name %s, %d contacts\n", pk[0], pk[1], pk[2], pk[3],
                name, the_mesh.contactCount());
}

void loop() {
  if (!radio_ok) {
    delay(1000);
    return;
  }
  the_mesh.loop();
  pollSerial();
  printEvents();
}
