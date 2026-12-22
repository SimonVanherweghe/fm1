# shellcheck shell=bash
# SPDX-License-Identifier: GPL-3.0-only
# What ESPHOME's build needs beside fm1-base's own tools, each pinned by its SHA-256 (or commit), into .toolchain/esphome/
# at the repository's root. To be sourced:   . firmwares/esphome/toolchain.sh && python3 base/tools/build.py firmwares/esphome
#   pi32v2-llvm   the open compiler for the FM-1's chip, with C++20 (github.com/jvitkauskas/pi32v2-llvm)
#   newlib, libstdc++   their headers alone, from Ubuntu's packages (the code is port/device's)
#   lwIP, ESPHome (port/requirements.txt: every package with its hash)
esph_tools() {
    local here root t f url sum
    here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)" || return 1
    root="$(cd "$here/../.." && pwd)" || return 1
    t="$root/.toolchain/esphome"
    mkdir -p "$t/dl" || return 1
    while read -r f sum url; do
        if ! echo "$sum  $t/dl/$f" | sha256sum -c --status 2>/dev/null; then
            curl -fsSL --retry 4 --retry-delay 3 -o "$t/dl/$f" "$url" || { echo "toolchain.sh: no $url" >&2; return 1; }
            echo "$sum  $t/dl/$f" | sha256sum -c --status || { echo "toolchain.sh: $f is not the one pinned" >&2; return 1; }
            rm -rf "$t/${f%%.*}"
        fi
        [ -e "$t/${f%%.*}/.ok" ] && continue
        rm -rf "$t/${f%%.*}"
        mkdir -p "$t/${f%%.*}"
        case $f in
        *.deb) dpkg-deb -x "$t/dl/$f" "$t/${f%%.*}" ;;
        *) tar -xf "$t/dl/$f" -C "$t/${f%%.*}" --strip-components=1 ;;
        esac || return 1
        touch "$t/${f%%.*}/.ok"
    done <<'PINS'
llvm.tar.xz a20e257b840eb6b212761bfa93a7f3804502940d0035d62790da3d42fefa31e3 https://github.com/jvitkauskas/pi32v2-llvm/releases/download/pi32v2-23.1.5-5/pi32v2-llvm-23.1.5-5-linux-x64.tar.xz
newlib.deb f945b12c3abc844e76eebc28cf7d99e9aefd7caec39583116ef29556b3c52414 http://archive.ubuntu.com/ubuntu/pool/universe/n/newlib/libnewlib-dev_4.4.0.20231231-2_all.deb
libstdcxx.deb 3d6c169c2aad240df24da73c052b0c9546d76c5824b6692f2fb52c95c6afcc2b http://archive.ubuntu.com/ubuntu/pool/universe/libs/libstdc++-arm-none-eabi/libstdc++-arm-none-eabi-dev_13.2.rel1-2+26_all.deb
PINS
    if [ "$(git -C "$t/lwip" rev-parse HEAD 2>/dev/null)" != 77dcd25a72509eb83f72b033d219b1d40cd8eb95 ]; then
        rm -rf "$t/lwip"
        git init -q "$t/lwip" || return 1
        git -C "$t/lwip" fetch -q --depth 1 https://github.com/lwip-tcpip/lwip.git 77dcd25a72509eb83f72b033d219b1d40cd8eb95 || return 1
        git -C "$t/lwip" checkout -q FETCH_HEAD || return 1
    fi
    if ! cmp -s "$here/port/requirements.txt" "$t/venv/requirements.txt"; then
        rm -rf "$t/venv"
        "$(command -v python3.12 || command -v python3)" -m venv "$t/venv" || return 1      # (the pins are for 3.12)
        "$t/venv/bin/pip" install -q --disable-pip-version-check --require-hashes -r "$here/port/requirements.txt" || return 1
        cp "$here/port/requirements.txt" "$t/venv/requirements.txt"
    fi
    export ESPH_ESPHOME="$t/venv/bin/python" ESPH_LWIP="$t/lwip"
    export ESPH_SYSROOT="$t/newlib/usr/include/newlib" ESPH_STL="$t/libstdcxx/usr/include/newlib/c++/13.2.1"
    export FM1B_OPEN_TC="$t/llvm/bin" FM1B_OPEN_CFLAGS=-mcpu=ac791n
    export FM1B_OPEN_LDFLAGS="$t/llvm/lib/clang/23/lib/pi32v2/libclang_rt.builtins.a"
}
esph_tools
