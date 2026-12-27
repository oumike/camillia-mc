// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from camillia-mt (same author, GPL-3.0).
#pragma once
// The Mesh Deck's LoRa Pager / Pager 1W expansion, and the board-neutral
// questions shared code asks about the hardware it adds.
//
// The Pager replaces the LoRa Junior module and brings a TCXO E22 radio, a
// buzzer, a vibration motor and a microSD slot. Whether one is fitted is only
// known at runtime: meshDeckProbePager() (mc/mc_target.cpp) decides it before
// storage and sound are used, so everything the Pager adds is gated on
// meshDeckPagerPresent(), never on the build alone. On every other board these
// helpers fold to compile-time constants.
#include "config.h"

#if defined(DEVICE_MESH_DECK)
// Probes the radio with the Pager's TCXO voltage. The first call does the work;
// it must run before anything mounts the card or plays a tone.
bool meshDeckProbePager();
// The probe's answer: true when the TCXO radio came up.
bool meshDeckPagerPresent();
// True when the probe got no reply at all from the radio: in practice a microSD
// card in the Pager that holds the shared MISO line.
bool meshDeckRadioBusBlocked();
#endif

// Can this unit make an alert sound right now? HAS_AUDIO_ALERTS says the build
// has a path; this says the hardware behind it is fitted.
inline bool boardAudioPresent() {
#if defined(DEVICE_MESH_DECK)
    return meshDeckPagerPresent();
#else
    return HAS_AUDIO_ALERTS != 0;
#endif
}

// Is a vibration motor fitted?
inline bool boardHapticPresent() {
#if defined(DEVICE_MESH_DECK)
    return meshDeckPagerPresent();
#else
    return HAS_HAPTIC != 0;
#endif
}
