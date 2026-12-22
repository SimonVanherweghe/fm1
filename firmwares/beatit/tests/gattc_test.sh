#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The Bluetooth half that the simulator does not run: sensor_gattc.c against simulated sensors (gattc_test.c), and
# ble_stack.c's list of files still base's.   firmwares/beatit/tests/gattc_test.sh
set -eu
cd "$(dirname "$0")/.."
b=../../base/bt/ble
mkdir -p build/tests
cc -std=gnu99 -g -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -fsanitize=address,undefined -I. -I$b \
    -o build/tests/gattc_test tests/gattc_test.c
build/tests/gattc_test
list() { sed -n 's/^#include "\([a-z0-9_]*\.c\)".*/\1/p' "$1" | grep -v -e stub -e gattc | tr '\n' ' '; }
[ "$(list ble_stack.c)" = "$(list $b/ble_stack.c)" ] || { echo "ble_stack.c: base's list changed"; exit 1; }
