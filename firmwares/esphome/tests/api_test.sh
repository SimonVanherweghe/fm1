#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The half that the simulator does not run: port/device/libc.c against the computer's C library, and ESPHome, lwIP,
# port/ and wifi_ip.c on this computer, with Home Assistant's client.
# As root (a TUN interface), after  . ./toolchain.sh :   firmwares/esphome/tests/api_test.sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/tests
s="-g -O1 -Wall -fsanitize=address,undefined -I."
cc $s -fno-builtin -o build/tests/libc_test tests/libc_test.c -lm
build/tests/libc_test
python3 port/build_port.py native
cc $s -Wno-unused-function -I../../base/wifi -c -o build/tests/frames.o tests/frames.c
c++ -std=gnu++20 $s -o build/tests/api_host tests/api_host.cpp build/tests/frames.o build/port/native/libesph.a
UBSAN_OPTIONS=halt_on_error=1 "$ESPH_ESPHOME" -W ignore tests/api_test.py build/tests/api_host
