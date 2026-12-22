# SPDX-License-Identifier: GPL-3.0-or-later
# Leaves meshcomod's BLE and ESP-NOW helpers out of the ESP32-P4 builds.
#
# meshcomod's build_as_lib.py compiles every helpers/esp32/*.cpp on any ESP32.
# The P4 has no Bluetooth or Wi-Fi radio of its own (the ESP32-C6 provides
# them over ESP-Hosted): SerialBLEInterface.cpp needs NimBLE-Arduino 1.4.3,
# which does not build there, and ESPNOWRadio.cpp needs a local Wi-Fi MAC.
# Neither is used by camillia-mc on these boards (MC_BLE_COMPANION=0).
#
# RAK12035_SoilMoisture.cpp has a non-void function that can fall off its end,
# which the P4's GCC 14 rejects (-Werror=return-type). It is only used with
# ENV_INCLUDE_RAK12035, which camillia-mc never sets.
#
# Middlewares are copied into each library builder's environment, so a pre:
# script reaches the library's sources too.

Import("env")  # noqa: F821  (SCons)

_SKIP = (
    "*/helpers/esp32/SerialBLEInterface.cpp",
    "*/helpers/esp32/ESPNOWRadio.cpp",
    "*/helpers/sensors/RAK12035_SoilMoisture.cpp",
)


def _skip(env, node):
    return None


for pattern in _SKIP:
    env.AddBuildMiddleware(_skip, pattern)  # noqa: F821
