#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Adapted from camillia-mt's scripts/build-upload-monitor.sh (same author, GPL-3.0).
# Build, upload and open the serial monitor for one board; or, with
# --just-build, compile every board without a device attached.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR/.."

ENV_NAME="tdeck"
ENV_EXPLICIT=false
ERASE_FIRST=false
FULLCLEAN=false
JUST_BUILD=false
# The CardputerZero is a Linux app, not a PlatformIO env: linux/build.sh builds
# it in Docker, and its .deb is installed over ssh.
CARDPUTER_ZERO=false
CZ_HOST="${CAMILLIA_CZ_HOST:-}"
# The ESP32-P4 boards build on pioarduino, in a PlatformIO core dir of their
# own (docs/BUILD.md); CAMILLIA_P4_PIO_CORE_DIR overrides it, as in release.sh.
DEFAULT_PIO_CORE_DIR="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
P4_PIO_CORE_DIR="${CAMILLIA_P4_PIO_CORE_DIR:-${DEFAULT_PIO_CORE_DIR}-p4}"

has_env() {
	grep -q "^\[env:$1\]" platformio.ini
}

# Every [env:NAME] in platformio.ini, in file order, so a new board is covered
# the day it lands. Except native, which is the host tests, not a firmware.
all_envs() {
	sed -n 's/^\[env:\(.*\)\]$/\1/p' platformio.ini | grep -vx native
}

env_label() {
	case "$1" in
		tdeck)            echo "LilyGo T-Deck Plus" ;;
		m9)               echo "Elecrow ThinkNode M9" ;;
		wio-tracker-l2)   echo "Seeed Wio Tracker L2" ;;
		mesh-deck)        echo "Attaky Mesh Deck / LoRa Pager / Pager 1W" ;;
		crowpanel-35)     echo "Elecrow CrowPanel Advance 3.5\"" ;;
		tlora-pager-tft)  echo "LilyGo T-LoRa Pager" ;;
		tdeck-pro)        echo "LilyGo T-Deck Pro V1.1" ;;
		p4-amoled-sx1262) echo "LilyGo T-Display P4 AMOLED (SX1262)" ;;
		p4-amoled-lr2021) echo "LilyGo T-Display P4 AMOLED (LR2021)" ;;
		tanmatsu)         echo "Nicolai Electronics Tanmatsu" ;;
		*)                echo "$1" ;;
	esac
}

# pio with the core dir the env needs.
run_pio_for_env() {
	local env_name="$1"
	shift
	case "$env_name" in
		p4-amoled-*|tanmatsu) PLATFORMIO_CORE_DIR="$P4_PIO_CORE_DIR" pio "$@" ;;
		*)                    pio "$@" ;;
	esac
}

select_env_or_exit() {
	if has_env "$1"; then
		ENV_NAME="$1"
		ENV_EXPLICIT=true
		return
	fi
	echo "Environment '$1' not found in platformio.ini"
	exit 1
}

prompt_for_device() {
	local options=()
	local env
	while IFS= read -r env; do
		[ -n "$env" ] && options+=("$env")
	done < <(all_envs)

	if [ ! -t 0 ]; then
		ENV_NAME="${options[0]}"
		echo "[PIO] Using device env: $ENV_NAME ($(env_label "$ENV_NAME"))"
		return
	fi

	echo "Select device to build for:"
	local i
	for i in "${!options[@]}"; do
		printf "  %d) %s (%s)\n" "$((i + 1))" "$(env_label "${options[$i]}")" "${options[$i]}"
	done
	local choice
	while true; do
		read -r -p "Enter choice [1-${#options[@]}]: " choice
		if [[ "$choice" =~ ^[0-9]+$ ]] && [ "$choice" -ge 1 ] && [ "$choice" -le "${#options[@]}" ]; then
			ENV_NAME="${options[$((choice - 1))]}"
			echo "[PIO] Selected device env: $ENV_NAME"
			return
		fi
		echo "Invalid selection. Please choose a number between 1 and ${#options[@]}."
	done
}

show_usage() {
	echo "Usage: $0 [BOARD] [--erase|-E] [--fullclean|-F] [--just-build|-B]"
	echo "Boards:"
	echo "  --tdeck, -t             LilyGo T-Deck Plus (tdeck)"
	echo "  --m9, -9                Elecrow ThinkNode M9 (m9)"
	echo "  --wio, -w               Seeed Wio Tracker L2 (wio-tracker-l2)"
	echo "  --mesh-deck, -M         Attaky Mesh Deck / LoRa Pager / Pager 1W (mesh-deck)"
	echo "  --crowpanel-35          Elecrow CrowPanel Advance 3.5\" (crowpanel-35)"
	echo "  --pager, -P             LilyGo T-LoRa Pager (tlora-pager-tft)"
	echo "  --tdeck-pro, -p         LilyGo T-Deck Pro V1.1 (tdeck-pro)"
	echo "  --p4-amoled-sx1262      LilyGo T-Display P4 AMOLED, SX1262"
	echo "  --p4-amoled-lr2021      LilyGo T-Display P4 AMOLED, LR2021"
	echo "  --tanmatsu              Nicolai Electronics Tanmatsu (tanmatsu)"
	echo "  --cardputer-zero, -Z    M5Stack CardputerZero app (.deb, built in Docker)"
	echo "  --env=NAME              Any environment in platformio.ini"
	echo "                          With none, you're asked."
	echo "Options:"
	echo "  --erase, -E       Erase the whole flash before uploading. This wipes the"
	echo "                    node identity, contacts and messages, and anything"
	echo "                    bmorcelli's Launcher had installed. The M9 erases and"
	echo "                    uploads in one esptool session (upload_erase)."
	echo "  --cz-host=USER@HOST  The CardputerZero to install on over ssh"
	echo "                    (default \$CAMILLIA_CZ_HOST)"
	echo "  --fullclean, -F   Run PlatformIO fullclean before building"
	echo "  --just-build, -B  Compile only - no upload, no monitor, no device needed."
	echo "                    Builds every environment, or just the one named."
	echo "                    Keeps going after a failure and prints a pass/fail"
	echo "                    summary; exits non-zero if any failed."
}

run_pio_target() {
	echo "[PIO] $2 ($ENV_NAME)..."
	run_pio_for_env "$ENV_NAME" run -e "$ENV_NAME" -t "$1"
}

# The Tanmatsu enumerates two USB serial ports: the ESP32-P4 and its ESP32-C6
# radio coprocessor. PlatformIO's auto-detect can pick the C6. That's harmless,
# because esptool aborts on the chip mismatch before writing anything. So try
# each port in turn and keep the first one that works for later steps.
DEVICE_PORT=""

serial_port_candidates() {
	local p
	for p in /dev/cu.usbmodem* /dev/ttyACM*; do
		[ -e "$p" ] && echo "$p"
	done
}

needs_port_fallback() {
	[ "$ENV_NAME" = "tanmatsu" ]
}

run_pio_flash_target() {
	local target="$1"
	local label="$2"

	if ! needs_port_fallback; then
		run_pio_target "$target" "$label"
		return
	fi

	local ports=()
	if [ -n "$DEVICE_PORT" ]; then
		ports=("$DEVICE_PORT")
	else
		local p
		while IFS= read -r p; do
			ports+=("$p")
		done < <(serial_port_candidates)
	fi

	if [ "${#ports[@]}" -eq 0 ]; then
		echo "[PIO] No USB serial ports found for $ENV_NAME. Is the device connected?"
		return 1
	fi

	local port
	for port in "${ports[@]}"; do
		echo "[PIO] $label ($ENV_NAME) on $port..."
		if run_pio_for_env "$ENV_NAME" run -e "$ENV_NAME" -t "$target" --upload-port "$port"; then
			DEVICE_PORT="$port"
			return 0
		fi
		echo "[PIO] $label failed on $port."
	done

	echo "[PIO] $label failed on every port: ${ports[*]}"
	return 1
}

format_duration() {
	local total="$1"
	local h=$((total / 3600)) m=$(((total % 3600) / 60)) s=$((total % 60))
	if [ "$h" -gt 0 ]; then
		printf "%dh %02dm %02ds" "$h" "$m" "$s"
	else
		printf "%dm %02ds" "$m" "$s"
	fi
}

# Builds the CardputerZero's .deb and installs it; with --just-build, only
# builds it.
run_cardputer_zero() {
	if [ "$ERASE_FIRST" = true ] || [ "$FULLCLEAN" = true ]; then
		echo "--erase and --fullclean do not apply to --cardputer-zero."
		exit 1
	fi
	if [ "$JUST_BUILD" = false ] && [ -z "$CZ_HOST" ]; then
		echo "Name the CardputerZero with --cz-host=USER@HOST, or use --just-build."
		exit 1
	fi
	if ! docker info >/dev/null 2>&1; then
		echo "Docker is not running; linux/build.sh needs it."
		exit 1
	fi
	linux/build.sh --deb
	[ "$JUST_BUILD" = true ] && return
	local deb remote
	deb="$(ls -t linux/build/camillia-mc-cardputer-zero-*_arm64.deb | head -1)"
	remote="$(basename "$deb")"   # in the home folder: the Zero's /tmp is a 32 MB tmpfs
	echo "[CZ] Installing $(basename "$deb") on $CZ_HOST..."
	scp "$deb" "$CZ_HOST:$remote"
	ssh -t "$CZ_HOST" "sudo apt-get install -y --reinstall './$remote' && rm -f '$remote' && /usr/share/APPLaunch/bin/camillia-mc-launch --menu"
}

for arg in "$@"; do
	case "$arg" in
		--tdeck|-t)             select_env_or_exit "tdeck" ;;
		--m9|-9)                select_env_or_exit "m9" ;;
		--wio|--wio-tracker-l2|-w) select_env_or_exit "wio-tracker-l2" ;;
		--mesh-deck|--attaky|-M) select_env_or_exit "mesh-deck" ;;
		--crowpanel-35)         select_env_or_exit "crowpanel-35" ;;
		--pager|-P)             select_env_or_exit "tlora-pager-tft" ;;
		--tdeck-pro|-p)         select_env_or_exit "tdeck-pro" ;;
		--p4-amoled-sx1262)     select_env_or_exit "p4-amoled-sx1262" ;;
		--p4-amoled-lr2021)     select_env_or_exit "p4-amoled-lr2021" ;;
		--tanmatsu)             select_env_or_exit "tanmatsu" ;;
		--cardputer-zero|-Z)    CARDPUTER_ZERO=true ;;
		--cz-host=*)            CZ_HOST="${arg#--cz-host=}" ;;
		--env=*)                select_env_or_exit "${arg#--env=}" ;;
		--erase|-E)       ERASE_FIRST=true ;;
		--fullclean|-F)   FULLCLEAN=true ;;
		--just-build|-B)  JUST_BUILD=true ;;
		--help|-h)        show_usage; exit 0 ;;
		*)
			echo "Unknown argument: $arg"
			show_usage
			exit 1
			;;
	esac
done

if [ "$CARDPUTER_ZERO" = true ]; then
	run_cardputer_zero
	exit 0
fi

if [ "$ENV_NAME" = "native" ]; then
	echo "native is the host tests: run 'pio test -e native'."
	exit 1
fi

if ! command -v pio >/dev/null 2>&1; then
	echo "PlatformIO CLI not found: install it or run from an environment that provides 'pio'."
	exit 1
fi

if [ "$JUST_BUILD" = true ]; then
	if [ "$ERASE_FIRST" = true ]; then
		echo "--erase needs a connected device; it cannot be combined with --just-build."
		exit 1
	fi

	BUILD_ENVS=()
	if [ "$ENV_EXPLICIT" = true ]; then
		BUILD_ENVS+=("$ENV_NAME")
	else
		while IFS= read -r env; do
			[ -n "$env" ] && BUILD_ENVS+=("$env")
		done < <(all_envs)
	fi
	if [ "${#BUILD_ENVS[@]}" -eq 0 ]; then
		echo "No environments found in platformio.ini"
		exit 1
	fi

	echo "[PIO] Build-only sweep over ${#BUILD_ENVS[@]} environment(s)."
	SWEEP_START_TS="$(date +%s)"
	RESULTS=()
	FAILED=0

	for env in "${BUILD_ENVS[@]}"; do
		echo
		echo "===================================================================="
		echo "[PIO] Building $env ($(env_label "$env"))"
		echo "===================================================================="
		ENV_START_TS="$(date +%s)"
		if [ "$FULLCLEAN" = true ]; then
			echo "[PIO] Full clean ($env)..."
			if ! run_pio_for_env "$env" run -e "$env" -t fullclean; then
				RESULTS+=("FAIL  $env  (fullclean)  $(format_duration $(($(date +%s) - ENV_START_TS)))")
				FAILED=$((FAILED + 1))
				continue
			fi
		fi
		# Failures are collected rather than aborting: the point of building
		# everything is to find out which ones are broken, not just the first.
		if run_pio_for_env "$env" run -e "$env"; then
			SIZE_NOTE=""
			ENV_BIN=".pio/build/${env}/firmware.bin"
			if [ -f "$ENV_BIN" ]; then
				SIZE_NOTE="  $(( $(wc -c <"$ENV_BIN") / 1024 )) KB"
			fi
			RESULTS+=("ok    $env  $(format_duration $(($(date +%s) - ENV_START_TS)))${SIZE_NOTE}")
		else
			RESULTS+=("FAIL  $env  $(format_duration $(($(date +%s) - ENV_START_TS)))")
			FAILED=$((FAILED + 1))
		fi
	done

	echo
	echo "===================================================================="
	echo "[PIO] Build summary"
	echo "===================================================================="
	for line in "${RESULTS[@]}"; do
		echo "  $line"
	done
	echo
	echo "[PIO] ${#BUILD_ENVS[@]} environment(s), $FAILED failed, total $(format_duration $(($(date +%s) - SWEEP_START_TS)))."
	if [ "$FAILED" -gt 0 ]; then
		exit 1
	fi
	exit 0
fi

if [ "$ENV_EXPLICIT" = false ]; then
	prompt_for_device
fi

UPLOAD_TARGET="upload"
UPLOAD_LABEL="Upload"
if [ "$ERASE_FIRST" = true ]; then
	if [ "$ENV_NAME" = "m9" ]; then
		UPLOAD_TARGET="upload_erase"
		UPLOAD_LABEL="Erase flash and upload"
	else
		run_pio_flash_target "erase" "Erasing device flash"
	fi
fi

BUILD_START_TS="$(date +%s)"
if [ "$FULLCLEAN" = true ]; then
	run_pio_target "fullclean" "Full clean"
fi
if needs_port_fallback; then
	# Build once up front so a compile error fails once, not once per port.
	echo "[PIO] Build ($ENV_NAME)..."
	run_pio_for_env "$ENV_NAME" run -e "$ENV_NAME"
fi
run_pio_flash_target "$UPLOAD_TARGET" "$UPLOAD_LABEL"
echo "[PIO] Build completed in $(format_duration $(($(date +%s) - BUILD_START_TS)))."

ELF_PATH=".pio/build/${ENV_NAME}/firmware.elf"
BIN_PATH=".pio/build/${ENV_NAME}/firmware.bin"
if [ -f "$ELF_PATH" ]; then
	ELF_SHA="$(shasum -a 256 "$ELF_PATH" | awk '{print $1}')"
	echo "[PIO] ELF SHA256: $ELF_SHA"
	echo "[PIO] Runtime monitor should show: ELF file SHA256: ${ELF_SHA:0:16}"
fi
if [ -f "$BIN_PATH" ]; then
	echo "[PIO] BIN SHA256: $(shasum -a 256 "$BIN_PATH" | awk '{print $1}')"
fi

if [ -n "$DEVICE_PORT" ]; then
	echo "[PIO] Monitor ($ENV_NAME) on $DEVICE_PORT..."
	run_pio_for_env "$ENV_NAME" run -e "$ENV_NAME" -t monitor --monitor-port "$DEVICE_PORT"
else
	run_pio_target "monitor" "Monitor"
fi
