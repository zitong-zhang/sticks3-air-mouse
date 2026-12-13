#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
cli="${ARDUINO_CLI:-arduino-cli}"
board='esp32:esp32:esp32s3:FlashMode=qio,FlashSize=8M,PartitionScheme=default_8MB,PSRAM=opi,CDCOnBoot=cdc,USBMode=hwcdc'
sketch=firmware/sticks3_air_mouse
if [[ $# -ne 0 && ( $# -ne 2 || "$1" != upload ) ]]; then
    echo "Usage: $0 [upload PORT]" >&2
    exit 2
fi
"$cli" compile --fqbn "$board" --output-dir "$PWD/build/firmware" "$sketch"
if [[ $# == 2 ]]; then
    "$cli" upload --fqbn "$board" -p "$2" --input-dir "$PWD/build/firmware" "$sketch"
fi
