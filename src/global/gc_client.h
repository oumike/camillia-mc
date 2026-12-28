// SPDX-License-Identifier: GPL-3.0-or-later
// Global's connection to its MQTT broker, on a task of its own: a DNS lookup or
// a TCP connect can block for seconds, and the mesh shares loop() with the UI.
// Everything here is called from loop(); messages cross in queues.
#pragma once

#include <stdint.h>

#include "global/gc_proto.h"

// Starts, stops or re-identifies the session. Cheap when nothing changed, so
// it can be called every pass. The task exists from the first run on.
void gcClientConfigure(bool run, uint32_t node, const char* name);
bool gcClientConnected();
// Queues a text (at most kGcSendCap bytes). False when offline or full. One
// that a dropped connection interrupts goes out when it is back.
// react_to: see gcEncodeText().
bool gcClientSend(uint32_t id, const char* text, uint32_t react_to = 0);
// The next message or name received; false when there is none.
bool gcClientPoll(GcIncoming& out);
