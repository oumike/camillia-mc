# SPDX-License-Identifier: GPL-3.0-or-later
# Camillia for MeshCore on the M5Stack CardputerZero (Linux, aarch64): the
# firmware from ../src, with meshcomod (MeshCore) inside, built as a launcher
# app and a desktop app. See docs/BUILD.md ("CardputerZero") and
# linux/build.sh. Adapted from camillia-mt linux/CMakeLists.txt.
cmake_minimum_required(VERSION 3.20)
if(POLICY CMP0169)
  cmake_policy(SET CMP0169 OLD)  # FetchContent_Populate: sources only, no add_subdirectory
endif()
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
project(camillia-mc-czero CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(FW ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set(PIO_INI ${CMAKE_CURRENT_SOURCE_DIR}/../platformio.ini)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../VERSION APP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PIO_INI})
file(READ ${PIO_INI} PIO_INI_TEXT)

# Every library is the version platformio.ini pins for the ESP32 builds;
# configure stops if the two disagree, so they cannot drift apart.
function(pio_pin needle)
  string(FIND "${PIO_INI_TEXT}" "${needle}" at)
  if(at LESS 0)
    message(FATAL_ERROR "platformio.ini no longer pins '${needle}': update linux/CMakeLists.txt to match")
  endif()
endfunction()

include(FetchContent)
# The PlatformIO registry serves its tarballs to the PlatformIO client only;
# each is checked against its registry SHA-256.
set(PIO_REGISTRY_UA "User-Agent: PlatformIO/6.1")
pio_pin("ALLFATHER-BV/meshcomod.git#9666d86d40ba8af8fa0cb0149a3a231784ad432a")
FetchContent_Declare(meshcomod
  URL https://github.com/ALLFATHER-BV/meshcomod/archive/9666d86d40ba8af8fa0cb0149a3a231784ad432a.tar.gz)
pio_pin("jgromes/RadioLib@7.8.1")
FetchContent_Declare(radiolib
  URL https://github.com/jgromes/RadioLib/archive/refs/tags/7.8.1.tar.gz)
pio_pin("rweather/Crypto@0.4.0")
FetchContent_Declare(crypto
  URL https://dl.registry.piolabs.com/download/rweather/library/Crypto/0.4.0/Crypto-0.4.0.tar.gz
  HTTP_HEADER "${PIO_REGISTRY_UA}"
  URL_HASH SHA256=1867740aad0d61bdcbac25f6dbc8eefe6eed9e7b37f48d9d0b9d80500ad431e0)
pio_pin("electroniccats/CayenneLPP@1.6.1")
FetchContent_Declare(cayennelpp
  URL https://dl.registry.piolabs.com/download/electroniccats/library/CayenneLPP/1.6.1/CayenneLPP-1.6.1.tar.gz
  HTTP_HEADER "${PIO_REGISTRY_UA}"
  URL_HASH SHA256=e3717ac5f6c17ee617cc129506989973acdd40ada8724c7cd1fad8c21e784423)
pio_pin("bblanchon/ArduinoJson@7.4.3")
FetchContent_Declare(arduinojson
  URL https://dl.registry.piolabs.com/download/bblanchon/library/ArduinoJson/7.4.3/ArduinoJson-7.4.3.tar.gz
  HTTP_HEADER "${PIO_REGISTRY_UA}"
  URL_HASH SHA256=5a6a61292733a365e9384ce6a3d61dbedf7125a814b1424a3417e3135dc25190)
pio_pin("densaugeo/base64@1.4.0")
FetchContent_Declare(base64
  URL https://dl.registry.piolabs.com/download/densaugeo/library/base64/1.4.0/base64-1.4.0.tar.gz
  HTTP_HEADER "${PIO_REGISTRY_UA}"
  URL_HASH SHA256=cfb062549d19647e0300c8f01b0b542a7482fcdb85d432552900d3909bf75e5c)
pio_pin("lvgl/lvgl@9.5.0")
FetchContent_Declare(lvgl
  URL https://github.com/lvgl/lvgl/archive/refs/tags/v9.5.0.tar.gz)
# LovyanGFX 1.2.35.
pio_pin("lovyan03/LovyanGFX.git#1b87851ce2890ee36c97a3e79dbfb6e3a3e725df")
FetchContent_Declare(lovyangfx
  URL https://github.com/lovyan03/LovyanGFX/archive/1b87851ce2890ee36c97a3e79dbfb6e3a3e725df.tar.gz)
# TinyGPSPlus 1.1.0 (library.json "1.1.0"; upstream has no tag for it).
pio_pin("mikalhart/TinyGPSPlus@1.1.0")
FetchContent_Declare(tinygps
  URL https://github.com/mikalhart/TinyGPSPlus/archive/c093432911f5e1a2f54844976d3a14ec212f2403.tar.gz)
pio_pin("knolleary/PubSubClient@2.8.0")
FetchContent_Declare(pubsubclient
  URL https://github.com/knolleary/pubsubclient/archive/refs/tags/v2.8.tar.gz)
foreach(dep meshcomod radiolib crypto cayennelpp arduinojson base64 lvgl lovyangfx tinygps pubsubclient)
  FetchContent_GetProperties(${dep})
  if(NOT ${dep}_POPULATED)
    FetchContent_Populate(${dep})
  endif()
endforeach()

# The ESP32 builds' PubSubClient topic-length fix, applied from the same
# OLD_*/NEW_* strings in tools/patch_pubsubclient_topiclen.py.
file(READ ${FW}/../tools/patch_pubsubclient_topiclen.py PUBSUB_PATCH)
file(READ ${pubsubclient_SOURCE_DIR}/src/PubSubClient.cpp PUBSUB_CPP)
function(pubsub_patch_string name out)
  string(FIND "${PUBSUB_PATCH}" "${name} = \"\"\"" at)
  if(at LESS 0)
    message(FATAL_ERROR "PubSubClient patch: ${name} missing")
  endif()
  string(LENGTH "${name} = \"\"\"" skip)
  math(EXPR at "${at} + ${skip}")
  string(SUBSTRING "${PUBSUB_PATCH}" ${at} -1 rest)
  string(FIND "${rest}" "\"\"\"" end)
  string(SUBSTRING "${rest}" 0 ${end} value)
  set(${out} "${value}" PARENT_SCOPE)
endfunction()
foreach(hunk READ LOOP)
  pubsub_patch_string(OLD_${hunk} old)
  pubsub_patch_string(NEW_${hunk} new)
  string(FIND "${PUBSUB_CPP}" "${old}" first)
  string(FIND "${PUBSUB_CPP}" "${old}" last REVERSE)
  if(first LESS 0 OR NOT first EQUAL last)
    message(FATAL_ERROR "PubSubClient patch: ${hunk} hunk does not match exactly once")
  endif()
  string(REPLACE "${old}" "${new}" PUBSUB_CPP "${PUBSUB_CPP}")
endforeach()
set(PUBSUB_SRC ${CMAKE_BINARY_DIR}/pubsubclient/PubSubClient.cpp)
file(CONFIGURE OUTPUT ${PUBSUB_SRC} CONTENT "${PUBSUB_CPP}" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${FW}/../tools/patch_pubsubclient_topiclen.py)

# The shim headers stand in for the Arduino core and ESP-IDF everywhere
# (with the arduino-core headers below, and LovyanGFX's pgmspace.h).
set(SHIM ${CMAKE_CURRENT_SOURCE_DIR}/app/shim)
set(ACORE_DIR ${CMAKE_BINARY_DIR}/arduino-core)
set(SHIM_INCS ${SHIM} ${ACORE_DIR} ${lovyangfx_SOURCE_DIR}/src)
set(PRELUDE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${SHIM}/cmc_linux_prelude.h>")

# String/Print/Stream from the arduino-esp32 core the ESP32 builds use
# (espressif32@7.0.1 = arduino-esp32 2.0.17), so they behave identically.
set(ACORE_DIR ${CMAKE_BINARY_DIR}/arduino-core)
set(ACORE_URL https://raw.githubusercontent.com/espressif/arduino-esp32/2.0.17/cores/esp32)
foreach(f WString.h WString.cpp Print.h Print.cpp Printable.h Stream.h Stream.cpp
          StreamString.h StreamString.cpp stdlib_noniso.h stdlib_noniso.c WCharacter.h)
  if(NOT EXISTS ${ACORE_DIR}/${f})
    file(DOWNLOAD ${ACORE_URL}/${f} ${ACORE_DIR}/${f} STATUS st)
    list(GET st 0 rc)
    if(NOT rc EQUAL 0)
      file(REMOVE ${ACORE_DIR}/${f})
      message(FATAL_ERROR "download ${f}: ${st}")
    endif()
  endif()
endforeach()

# The MeshCore build flags of platformio.ini [mc_common] and the radio flags of
# the T-Deck environment, less ESP32_PLATFORM: meshcomod must take its
# portable paths here. P_LORA_SCLK stays undefined so std_init() leaves the
# bus alone: the radio is on spidev (app/../hal/linux_hal.cpp).
# -DCMC_SIM_RADIO=ON, for trying the apps without a cap: linux/sim/sim_radio.h.
option(CMC_SIM_RADIO "Simulated radio between local copies, for testing" OFF)
set(RADIO_WRAPPER CustomSX1262Wrapper)
set(SIM_SRC "")
if(CMC_SIM_RADIO)
  set(RADIO_WRAPPER SimRadio)
  set(SIM_SRC ${CMAKE_CURRENT_SOURCE_DIR}/sim/sim_radio.cpp)
endif()
set(MC_DEFS
  MC_VENDORED_TOUCH_APP RADIOLIB_STATIC_ONLY=1 RADIOLIB_GODMODE=1
  RADIOLIB_EXCLUDE_CC1101=1 RADIOLIB_EXCLUDE_RF69=1 RADIOLIB_EXCLUDE_SX1231=1
  RADIOLIB_EXCLUDE_SI443X=1 RADIOLIB_EXCLUDE_RFM2X=1 RADIOLIB_EXCLUDE_SX128X=1
  RADIOLIB_EXCLUDE_AFSK=1 RADIOLIB_EXCLUDE_AX25=1 RADIOLIB_EXCLUDE_HELLSCHREIBER=1
  RADIOLIB_EXCLUDE_MORSE=1 RADIOLIB_EXCLUDE_APRS=1 RADIOLIB_EXCLUDE_BELL=1
  RADIOLIB_EXCLUDE_RTTY=1 RADIOLIB_EXCLUDE_SSTV=1
  MAX_CONTACTS=350 MAX_GROUP_CHANNELS=40
  USE_SX1262 RADIO_CLASS=CustomSX1262 WRAPPER_CLASS=${RADIO_WRAPPER}
  LORA_FREQ=869.618 LORA_BW=62.5 LORA_SF=8 LORA_TX_POWER=22
  # The Cap LoRa-1262: TCXO at 3.0 V and DIO2 as the RF switch, as camillia-mt
  # drives it (src/mesh_radio.cpp, MESH_TCXO_V for DEVICE_CARDPUTER_ZERO).
  SX126X_DIO3_TCXO_VOLTAGE=3.0f SX126X_DIO2_AS_RF_SWITCH=true
  SX126X_CURRENT_LIMIT=140 SX126X_RX_BOOSTED_GAIN=1)

file(GLOB RADIOLIB_SRC
  ${radiolib_SOURCE_DIR}/src/*.cpp
  ${radiolib_SOURCE_DIR}/src/utils/*.cpp
  ${radiolib_SOURCE_DIR}/src/protocols/PhysicalLayer/*.cpp
  ${radiolib_SOURCE_DIR}/src/modules/SX126x/*.cpp)
add_library(radiolib STATIC ${RADIOLIB_SRC})
target_include_directories(radiolib PUBLIC ${radiolib_SOURCE_DIR}/src)
target_compile_definitions(radiolib PUBLIC ${MC_DEFS})

# rweather Crypto, less its ESP32 AES and its EEPROM-seeded RNG: the kernel's
# CSPRNG stands in for RNG (app/arduino_app.cpp).
set(CRYPTO_DIR ${crypto_SOURCE_DIR})
add_library(crypto STATIC
  ${CRYPTO_DIR}/AES128.cpp ${CRYPTO_DIR}/AES192.cpp ${CRYPTO_DIR}/AES256.cpp
  ${CRYPTO_DIR}/AESCommon.cpp ${CRYPTO_DIR}/BlockCipher.cpp ${CRYPTO_DIR}/BigNumberUtil.cpp
  ${CRYPTO_DIR}/Crypto.cpp ${CRYPTO_DIR}/Hash.cpp ${CRYPTO_DIR}/SHA256.cpp
  ${CRYPTO_DIR}/SHA512.cpp ${CRYPTO_DIR}/Curve25519.cpp ${CRYPTO_DIR}/Ed25519.cpp)
target_include_directories(crypto PUBLIC ${CRYPTO_DIR} PRIVATE ${SHIM_INCS})

# meshcomod: the MeshCore core and the helpers src/mc/ uses.
set(MCM ${meshcomod_SOURCE_DIR})
file(GLOB ED25519_SRC ${MCM}/lib/ed25519/*.c)
add_library(meshcore STATIC
  ${MCM}/src/Dispatcher.cpp ${MCM}/src/Identity.cpp ${MCM}/src/Mesh.cpp
  ${MCM}/src/Packet.cpp ${MCM}/src/Utils.cpp
  ${MCM}/src/helpers/AdvertDataHelpers.cpp ${MCM}/src/helpers/BaseChatMesh.cpp
  ${MCM}/src/helpers/StaticPoolPacketManager.cpp ${MCM}/src/helpers/TransportKeyStore.cpp
  ${MCM}/src/helpers/TxtDataHelpers.cpp
  ${MCM}/src/helpers/radiolib/RadioLibWrappers.cpp
  ${cayennelpp_SOURCE_DIR}/src/CayenneLPP.cpp ${cayennelpp_SOURCE_DIR}/src/CayenneLPPPolyline.cpp
  ${ED25519_SRC})
target_include_directories(meshcore PUBLIC ${MCM}/src ${MCM}/lib/ed25519
  ${cayennelpp_SOURCE_DIR}/src ${arduinojson_SOURCE_DIR}/src ${base64_SOURCE_DIR}/src
  PRIVATE ${SHIM_INCS})
target_compile_options(meshcore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> -Wno-cpp ${PRELUDE})
target_link_libraries(meshcore PUBLIC radiolib crypto)

find_library(MBEDCRYPTO_STATIC NAMES libmbedcrypto.a)
if(MBEDCRYPTO_STATIC)
  set(MBEDCRYPTO ${MBEDCRYPTO_STATIC})
else()
  find_library(MBEDCRYPTO NAMES mbedcrypto REQUIRED)
endif()
# TLS for WiFiClientSecure (OTA), static like mbedcrypto so the device needs no
# extra packages.
foreach(lib mbedtls mbedx509)
  string(TOUPPER ${lib} var)
  find_library(${var}_STATIC NAMES lib${lib}.a)
  if(${var}_STATIC)
    set(${var} ${${var}_STATIC})
  else()
    find_library(${var} NAMES ${lib} REQUIRED)
  endif()
endforeach()
find_package(Threads REQUIRED)

file(GLOB_RECURSE LVGL_SRC ${lvgl_SOURCE_DIR}/src/*.c)
file(GLOB_RECURSE LGFX_SRC
  ${lovyangfx_SOURCE_DIR}/src/lgfx/v1/*.cpp ${lovyangfx_SOURCE_DIR}/src/lgfx/v1/*.c
  ${lovyangfx_SOURCE_DIR}/src/lgfx/utility/*.c ${lovyangfx_SOURCE_DIR}/src/lgfx/Fonts/efont/*.c
  ${lovyangfx_SOURCE_DIR}/src/lgfx/Fonts/IPA/*.c)
list(FILTER LGFX_SRC EXCLUDE REGEX "/platforms/(esp|rp2040|samd|stm32|spresense|arduino|sdl|opencv)")
add_library(lgfx_fb STATIC ${LGFX_SRC})
target_include_directories(lgfx_fb PUBLIC ${lovyangfx_SOURCE_DIR}/src)
target_compile_definitions(lgfx_fb PUBLIC LGFX_LINUX_FB=1)

# The firmware sources: the T-Deck environment's build_src_filter, read from
# platformio.ini so the two builds compile the same files. The companion link
# (BLE through NimBLE, USB serial) has no Linux transport yet:
# app/mc_companion_linux.cpp stands in for src/mc/mc_companion.cpp.
string(FIND "${PIO_INI_TEXT}" "\n[env:tdeck]" at)
if(at LESS 0)
  message(FATAL_ERROR "platformio.ini has no [env:tdeck]")
endif()
math(EXPR at "${at} + 1")
string(SUBSTRING "${PIO_INI_TEXT}" ${at} -1 TDECK_ENV)
string(FIND "${TDECK_ENV}" "\n[" end)
string(SUBSTRING "${TDECK_ENV}" 0 ${end} TDECK_ENV)
string(REGEX MATCH "\nbuild_src_filter[ \t]*=[^\n]*(\n[ \t]+[^\n]*)*" TDECK_FILTER "${TDECK_ENV}")
string(REGEX MATCHALL "\\+<[^>]+>" TDECK_ENTRIES "${TDECK_FILTER}")
if(NOT TDECK_ENTRIES)
  message(FATAL_ERROR "platformio.ini [env:tdeck] build_src_filter not found")
endif()
set(APP_FW_SRC "")
foreach(e ${TDECK_ENTRIES})
  string(REGEX REPLACE "^\\+<(.*)>$" "\\1" e "${e}")
  if(e MATCHES "/$")
    file(GLOB_RECURSE found ${FW}/${e}*.c ${FW}/${e}*.cpp)
    list(APPEND APP_FW_SRC ${found})
  else()
    list(APPEND APP_FW_SRC ${FW}/${e})
  endif()
endforeach()
list(REMOVE_ITEM APP_FW_SRC ${FW}/mc/mc_companion.cpp)
set(APP_FONT_SRC ${APP_FW_SRC})
list(FILTER APP_FONT_SRC INCLUDE REGEX "\\.c$")
list(FILTER APP_FW_SRC EXCLUDE REGEX "\\.c$")
file(GLOB APP_SHIM_SRC app/*.cpp)

# Two builds of the app, from the same sources:
#   camillia-mc          on the LCD, started from the launcher (APPLaunch);
#   camillia-mc-desktop  the same 320x170 UI in an SDL window on the Raspberry
#                        Pi desktop, drawn at twice the size (CMC_DESKTOP).
# camillia-mt's CZERO_DESKTOP (an 800x480 layout) is left off in both: this
# UI is the LCD's at any size.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
function(add_camillia_mc name desktop)
  add_library(lvgl_${name} STATIC ${LVGL_SRC} ${APP_FONT_SRC})
  target_include_directories(lvgl_${name} PUBLIC ${FW} ${lvgl_SOURCE_DIR} ${SHIM})
  target_compile_definitions(lvgl_${name} PUBLIC LV_CONF_INCLUDE_SIMPLE=1 DEVICE_CARDPUTER_ZERO=1
    UI_LVGL_POC=1 CMC_DESKTOP=${desktop})

  add_executable(${name} ${APP_FW_SRC} ${APP_SHIM_SRC}
    ${ACORE_DIR}/WString.cpp ${ACORE_DIR}/Print.cpp ${ACORE_DIR}/Stream.cpp
    ${ACORE_DIR}/StreamString.cpp ${ACORE_DIR}/stdlib_noniso.c
    ${tinygps_SOURCE_DIR}/src/TinyGPS++.cpp
    ${PUBSUB_SRC}
    ${SIM_SRC}
    ui/keyboard.cpp hal/linux_hal.cpp hal/linux_board.cpp)
  # TinyGPS++ brings its own millis() unless ARDUINO is set; the shim has one.
  set_source_files_properties(${tinygps_SOURCE_DIR}/src/TinyGPS++.cpp
    TARGET_DIRECTORY ${name} PROPERTIES COMPILE_DEFINITIONS ARDUINO=10819)
  target_compile_definitions(${name} PRIVATE APP_VERSION="${APP_VERSION}"
    CMC_SIM_RADIO=$<BOOL:${CMC_SIM_RADIO}>)
  # app/shim first so its Arduino.h and ESP-IDF stand-ins win; ACORE_DIR for the
  # String/Print/Stream headers they include.
  target_include_directories(${name} PRIVATE ${SHIM} ${ACORE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}
    ${FW} ${FW}/hal ${tinygps_SOURCE_DIR}/src ${pubsubclient_SOURCE_DIR}/src)
  target_compile_options(${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> -Wno-cpp ${PRELUDE})
  target_link_libraries(${name} PRIVATE lvgl_${name} lgfx_fb meshcore
    ${MBEDTLS} ${MBEDX509} ${MBEDCRYPTO} Threads::Threads m)
  if(desktop)
    target_link_libraries(${name} PRIVATE PkgConfig::SDL2)
  endif()
endfunction()
add_camillia_mc(camillia-mc 0)
add_camillia_mc(camillia-mc-desktop 1)

# ── camillia-mc-gtk: Camillia as a GTK desktop app ───────────────────────────
# The mesh and the firmware sources it runs on, without the LVGL UI and what
# only it uses, behind a GTK window, as camillia-mt's camillia-gtk. The core
# runs on a thread of its own (gtk/core_host.cpp); the GTK sources compile
# apart from it, without app/shim on their include path, and share only
# gtk/core_host.h with it. The .deb installs it as the desktop app, in place of
# camillia-mc-desktop, which still builds.
#
# It links every file it is given, so a source that only the LVGL UI uses
# belongs in APP_UI_SRC.
set(APP_UI_SRC main_lvgl.cpp keyboard.cpp power_mgr.cpp emoji_font.cpp cjk_font.cpp)
list(TRANSFORM APP_UI_SRC PREPEND ${FW}/)
set(APP_CORE_SRC ${APP_FW_SRC})
list(REMOVE_ITEM APP_CORE_SRC ${APP_UI_SRC})
set(APP_CORE_SHIM_SRC
  app_exit_linux.cpp arduino_app.cpp czero_process.cpp esp_linux.cpp freertos_linux.cpp
  fs_linux.cpp http_client_linux.cpp mc_companion_linux.cpp net_linux.cpp nvs_linux.cpp
  preferences_linux.cpp serial_tty.cpp system_linux.cpp web_server_linux.cpp)
list(TRANSFORM APP_CORE_SHIM_SRC PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/app/)

pkg_check_modules(GTKMM REQUIRED IMPORTED_TARGET gtkmm-3.0)
add_library(camillia_mc_gtk_core OBJECT ${APP_CORE_SRC} ${APP_CORE_SHIM_SRC}
  ${ACORE_DIR}/WString.cpp ${ACORE_DIR}/Print.cpp ${ACORE_DIR}/Stream.cpp
  ${ACORE_DIR}/StreamString.cpp ${ACORE_DIR}/stdlib_noniso.c
  ${tinygps_SOURCE_DIR}/src/TinyGPS++.cpp
  ${PUBSUB_SRC}
  ${SIM_SRC}
  hal/linux_hal.cpp hal/linux_board.cpp gtk/core_host.cpp gtk/chat_store.cpp
  gtk/node_store.cpp gtk/settings_store.cpp gtk/tool_store.cpp gtk/map_store.cpp
  gtk/web_host.cpp)
set_source_files_properties(${tinygps_SOURCE_DIR}/src/TinyGPS++.cpp
  TARGET_DIRECTORY camillia_mc_gtk_core PROPERTIES COMPILE_DEFINITIONS ARDUINO=10819)
# LVGL and LovyanGFX for their headers only.
target_compile_definitions(camillia_mc_gtk_core PRIVATE DEVICE_CARDPUTER_ZERO=1
  APP_VERSION="${APP_VERSION}" CMC_SIM_RADIO=$<BOOL:${CMC_SIM_RADIO}> LGFX_LINUX_FB=1
  LV_CONF_INCLUDE_SIMPLE=1 UI_LVGL_POC=1)
target_include_directories(camillia_mc_gtk_core PRIVATE ${SHIM} ${ACORE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR} ${FW} ${FW}/hal ${tinygps_SOURCE_DIR}/src
  ${pubsubclient_SOURCE_DIR}/src ${lovyangfx_SOURCE_DIR}/src ${lvgl_SOURCE_DIR})
target_compile_options(camillia_mc_gtk_core PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> -Wno-cpp ${PRELUDE})
target_link_libraries(camillia_mc_gtk_core PRIVATE meshcore
  ${MBEDTLS} ${MBEDX509} ${MBEDCRYPTO} Threads::Threads m)

add_executable(camillia-mc-gtk gtk/main_gtk.cpp gtk/main_window.cpp gtk/chat_view.cpp
  gtk/node_view.cpp gtk/server_window.cpp gtk/prefs_window.cpp gtk/channel_dialog.cpp
  gtk/tools_window.cpp gtk/map_window.cpp gtk/home_view.cpp gtk/notifier.cpp gtk/ui_util.cpp)
target_link_libraries(camillia-mc-gtk PRIVATE camillia_mc_gtk_core PkgConfig::GTKMM)

# The .deb (linux/build.sh --deb, `cpack -G DEB` in build/): what
# install/install.sh puts on the device, under /usr/share/APPLaunch, for the
# CardputerZero App Store (linux/packaging/app-builder.json) and the GitHub
# release. Every path carries the camillia-mc name, so it installs beside
# camillia-mt's "camillia" package without a conflict.
string(REGEX REPLACE "^v" "" APP_DEB_VERSION "${APP_VERSION}")
set(ICON share/images/camillia-mc.png)   # relative to /usr/share/APPLaunch, as the stock entries
configure_file(install/camillia-mc.desktop ${CMAKE_CURRENT_BINARY_DIR}/camillia-mc.desktop @ONLY)
install(TARGETS camillia-mc camillia-mc-gtk RUNTIME DESTINATION share/APPLaunch/bin)
# The desktop app under the LVGL window's name too, for a menu entry that runs it.
file(CREATE_LINK camillia-mc-gtk ${CMAKE_CURRENT_BINARY_DIR}/camillia-mc-desktop.link SYMBOLIC)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/camillia-mc-desktop.link DESTINATION share/APPLaunch/bin
  RENAME camillia-mc-desktop)
install(PROGRAMS install/camillia-mc-launch DESTINATION share/APPLaunch/bin)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/camillia-mc.desktop DESTINATION share/APPLaunch/applications)
install(FILES install/camillia-mc.png DESTINATION share/APPLaunch/share/images)
# The desktop menu entry, its icon and the Radio submenu that holds it. The
# store allows no files in usr/share/applications, so the app copies them into
# ~/.local/share and ~/.config/menus at each start (app/czero_process.cpp).
install(FILES install/camillia-mc-desktop.desktop DESTINATION share/camillia-mc RENAME camillia-mc.desktop)
install(FILES install/camillia-mc-radio.menu install/camillia-mc-radio.directory DESTINATION share/camillia-mc)
install(FILES install/camillia-mc.png DESTINATION share/camillia-mc)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE DESTINATION share/doc/camillia-mc RENAME copyright)
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME camillia-mc)
set(CPACK_PACKAGE_VERSION "${APP_DEB_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "camillia-mc-cardputer-zero-${APP_VERSION}_arm64")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_PACKAGE_CONTACT "oumike <michael.cojocari@gmail.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Camillia for MeshCore: MeshCore messaging on the Cap LoRa-1262")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
  "MeshCore chat, direct messages, contacts and channels for the M5Stack CardputerZero\n with the Cap LoRa-1262. Works with stock MeshCore nodes.")
set(CPACK_DEBIAN_PACKAGE_SECTION APPLaunch)
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/oumike/camillia-mc")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# Wi-Fi status comes from NetworkManager, keyboards from BlueZ; both ship on the device.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "network-manager, bluez")
set(CPACK_STRIP_FILES ON)
include(CPack)
