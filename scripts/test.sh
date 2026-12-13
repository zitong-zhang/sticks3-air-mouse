#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Ifirmware/sticks3_air_mouse/src tests/test.cpp -o build/tests
./build/tests
