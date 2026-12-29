#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The cryptography against the standards' examples, and car_proto.h against a car made of Tesla's own Go code.
#   firmwares/teslatunes/tests/proto_test.sh [CLONE]     CLONE: github.com/teslamotors/vehicle-command (else fetched)
# The second half needs Go (1.23 or later).
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/tests
CC="cc -I. -std=gnu99 -g -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined"
$CC -o build/tests/crypto_test tests/crypto_test.c
build/tests/crypto_test
$CC -o build/tests/proto_test tests/proto_test.c
T=${1:-build/tests/vehicle-command}
if [ ! -d "$T" ]; then
    git init -q "$T"
    git -C "$T" fetch -q --depth 1 https://github.com/teslamotors/vehicle-command c5bdbc35ed54bd62d68b0db997c189b6fdffbf2f
    git -C "$T" checkout -q FETCH_HEAD
fi
mkdir -p "$T/cmd/teslatunes-car"
cp tests/proto_test.go "$T/cmd/teslatunes-car/main.go"
here=$PWD
(cd "$T" && ${GO:-go} build -o "$here/build/tests/car" ./cmd/teslatunes-car)
build/tests/car build/tests/proto_test
