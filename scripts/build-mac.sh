#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
swiftc -O mac/*.swift -Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist \
    -Xlinker "$PWD/mac/Info.plist" -o build/sticks3-mouse
./build/sticks3-mouse --selftest
