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
		tdeck) echo "LilyGo T-Deck Plus" ;;
		wio-tracker-l2) echo "Seeed Wio Tracker L2" ;;
		*)     echo "$1" ;;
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

	if [ "${#options[@]}" -eq 0 ]; then
		echo "No device environments found in platformio.ini"
		exit 1
	fi
	if [ "${#options[@]}" -eq 1 ] || [ ! -t 0 ]; then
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
	echo "Usage: $0 [--tdeck|-t] [--wio|-w] [--env=NAME] [--erase|-E] [--fullclean|-F] [--just-build|-B]"
	echo "  --tdeck, -t       Use the T-Deck Plus environment (tdeck)"
	echo "  --wio, -w         Use the Wio Tracker L2 environment (wio-tracker-l2)"
	echo "  --env=NAME        Use any environment in platformio.ini"
	echo "                    With neither, you're asked (or the only board is used)."
	echo "  --erase, -E       Erase the whole flash before uploading. This wipes the"
	echo "                    node identity, contacts and messages, and anything"
	echo "                    bmorcelli's Launcher had installed."
	echo "  --fullclean, -F   Run PlatformIO fullclean before building"
	echo "  --just-build, -B  Compile only - no upload, no monitor, no device needed."
	echo "                    Builds every environment, or just the one named."
	echo "                    Keeps going after a failure and prints a pass/fail"
	echo "                    summary; exits non-zero if any failed."
}

run_pio_target() {
	echo "[PIO] $2 ($ENV_NAME)..."
	pio run -e "$ENV_NAME" -t "$1"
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

for arg in "$@"; do
	case "$arg" in
		--tdeck|-t)       select_env_or_exit "tdeck" ;;
		--wio|-w)         select_env_or_exit "wio-tracker-l2" ;;
		--env=*)          select_env_or_exit "${arg#--env=}" ;;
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
			if ! pio run -e "$env" -t fullclean; then
				RESULTS+=("FAIL  $env  (fullclean)  $(format_duration $(($(date +%s) - ENV_START_TS)))")
				FAILED=$((FAILED + 1))
				continue
			fi
		fi
		# Failures are collected rather than aborting: the point of building
		# everything is to find out which ones are broken, not just the first.
		if pio run -e "$env"; then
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

if [ "$ERASE_FIRST" = true ]; then
	run_pio_target "erase" "Erasing device flash"
fi

BUILD_START_TS="$(date +%s)"
if [ "$FULLCLEAN" = true ]; then
	run_pio_target "fullclean" "Full clean"
fi
run_pio_target "upload" "Upload"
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

run_pio_target "monitor" "Monitor"
