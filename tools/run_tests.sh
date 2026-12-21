#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The tests of every firmware (or the ones named) in fm1-base's host simulator: each firmwares/NAME/tests/*.txt but
# screens.txt (that one makes the docs' screenshots). Needs no JieLi toolchain.
#   tools/run_tests.sh [NAME ...]
set -u
cd "$(dirname "$0")/.."
PY="${PYTHON:-python3}"
[ $# -gt 0 ] || set -- $(ls firmwares)
FAIL=0
for p in "$@"; do
    d="firmwares/$p"
    out="$d/build/tests"
    mkdir -p "$out"
    if ! "$PY" base/tools/build.py "$d" --host > "$out/build.log" 2>&1; then
        echo "  FAIL $p: host build"; tail -20 "$out/build.log"; FAIL=1; continue
    fi
    bin=$(ls "$d"/build/host/*_host 2>/dev/null | head -1)
    for t in "$d"/tests/*.txt; do
        [ -e "$t" ] || continue
        n=$(basename "$t" .txt)
        [ "$n" = screens ] && continue
        if "$bin" "$t" "$out" > "$out/$n.log" 2>&1 && ! grep -q "EXPECTATIONS FAILED" "$out/$n.log"; then
            echo "  ok   $p/$n"
        else
            echo "  FAIL $p/$n (see $out/$n.log)"; grep FAIL "$out/$n.log" | head -10 | sed 's/^/       /'; FAIL=1
        fi
    done
done
exit $FAIL
