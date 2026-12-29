// SPDX-License-Identifier: GPL-3.0-or-later
// What the app saves when it leaves. The CardputerZero app exits on
// SIGINT/SIGTERM (the launcher's Home long-press) rather than losing power, so
// main_linux.cpp's czeroExit() calls this first: the UI config and whatever the
// mesh has not yet written (contacts, message history).
#include "config_store.h"
#include "global/gc_chat.h"
#include "mc/mc_mesh.h"

void linuxAppFlushBeforeExit() {
    flushPersistentState();
    the_mesh.saveNow();
    gcSaveNow();
}
