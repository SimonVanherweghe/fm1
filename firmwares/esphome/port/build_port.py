#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""ESPHome for the FM-1: esphome.yaml -> C++ (ESPHome's own generator) -> the port -> assembly for fm1-base's build.

    port/build_port.py device     for the FM-1: build/port/device/*.s (fm1.toml's conf_gen prints their list, "asm = [...]")
    port/build_port.py native     for this computer: build/port/native/libesph.a (tests/api_test.sh)

ESPHome has no FM-1 among its platforms. The port takes the one meant for computers (host) and swaps the files that
talk to an operating system for the FM-1's (port/platform, port/net.cpp), and has lwIP under ESPHome's sockets.
Needs (toolchain.sh fetches them, pinned): ESPH_ESPHOME, a Python with ESPHome; ESPH_LWIP, lwIP's sources; and for the
device FM1B_OPEN_TC, the open pi32v2 clang, and ESPH_SYSROOT and ESPH_STL, newlib's and libstdc++'s headers. Without FM1B_OPEN_TC
"device" does nothing: the simulator (tools/run_tests.sh) runs the app with a stand-in for ESPHome."""
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

APP = Path(__file__).resolve().parents[1]
PORT = APP / "port"
OUT = APP / "build" / "port"
# ESPHome files the port replaces or has no use for
DROP = ["core/wake/wake_host.cpp", "components/host/core.cpp", "components/host/hal.cpp", "components/host/helpers.cpp",
        "components/host/preferences.cpp", "components/host/gpio.cpp", "components/logger/logger_host.cpp",
        "components/logger/task_log_buffer_host.cpp", "components/mdns/mdns_host.cpp",
        "components/socket/bsd_sockets_impl.cpp"]
# and the ones it changes: (file, from, to), each must be there
EDITS = [
    ("core/defines.h", "#define USE_SOCKET_IMPL_BSD_SOCKETS", "#define USE_SOCKET_IMPL_LWIP_TCP"),
    ("core/defines.h", "#define ESPHOME_THREAD_MULTI_ATOMICS", "#define ESPHOME_THREAD_SINGLE"),
    ("core/defines.h", "#define USE_ESPHOME_TASK_LOG_BUFFER", ""),
    ("core/defines.h", "#define MAX_API_CONNECTIONS 8", "#define MAX_API_CONNECTIONS 3"),
    ("core/defines.h", '#define ESPHOME_BOARD "host"', '#define ESPHOME_BOARD "FM-1"'),
    ("core/defines.h", '#define ESPHOME_VARIANT "HOST"', '#define ESPHOME_VARIANT "AC791N"'),
    ("components/host/hal.h", "return pthread_equal(pthread_self(), main_loop_thread()) != 0;", "return true;"),
    ("components/host/hal.h", "::sched_yield();", ""),
    ("components/host/hal.h", "main_loop_thread() = pthread_self();", ""),
    ("components/api/api_connection.cpp", '#define ESPHOME_MANUFACTURER "Host"', '#define ESPHOME_MANUFACTURER "M-VAVE"'),
    # the log as on a chip without threads
    ("components/logger/logger.h", "USE_HOST", "ESPH_NO_HOST"),
    ("components/logger/logger.cpp", "USE_HOST", "ESPH_NO_HOST"),
    ("components/logger/log_buffer.h", "USE_HOST", "ESPH_NO_HOST"),
    ("../main.cpp", "logger_logger_id->create_pthread_key();", ""),
    # (its only floats in a log line: they go as doubles, which the FM-1's FPU has not and fm1-base's build refuses)
    ("components/number/number_call.cpp", "\"'%s': %f %s %s %f\", LOG_STR_ARG(this->parent_->get_log_name()), val,",
     "\"'%s': %d %s %s %d\", LOG_STR_ARG(this->parent_->get_log_name()), (int) val,"),
    ("components/number/number_call.cpp", "LOG_STR_ARG(limit_type), limit);", "LOG_STR_ARG(limit_type), (int) limit);"),
    # the addresses are lwIP's, as on the ESP8266
    ("components/network/ip_address.h", "#ifdef USE_HOST\n#include <arpa/inet.h>", "#include <lwip/ip_addr.h>\n#if 0"),
    ("components/network/ip_address.h", "#elif defined(USE_HOST)", "#elif 0"),
    ("components/socket/socket.cpp", "USE_HOST", "ESPH_NO_HOST"),
]
LWIP = ["core/init.c", "core/def.c", "core/inet_chksum.c", "core/ip.c", "core/mem.c", "core/memp.c", "core/netif.c",
        "core/pbuf.c", "core/tcp.c", "core/tcp_in.c", "core/tcp_out.c", "core/timeouts.c", "core/udp.c",
        "core/ipv4/icmp.c", "core/ipv4/igmp.c", "core/ipv4/ip4.c", "core/ipv4/ip4_addr.c", "apps/mdns/mdns.c",
        "apps/mdns/mdns_domain.c", "apps/mdns/mdns_out.c"]


def env(name):
    v = os.environ.get(name)
    if not v:
        sys.exit(f"build_port: {name} is not set (. ./toolchain.sh)")
    return Path(v)


def run(cmd, **kw):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)
    if r.returncode:
        sys.stderr.write(r.stdout[-6000:] + r.stderr[-6000:])
        sys.exit(f"build_port: {Path(str(cmd[0])).name} failed")
    return r.stdout


def generate():
    """esphome.yaml's C++ in build/port/gen, with the port's changes; its src directory"""
    gen = OUT / "gen"
    shutil.rmtree(gen, ignore_errors=True)
    gen.mkdir(parents=True)
    shutil.copy(APP / "esphome.yaml", gen / "esphome.yaml")
    shutil.copytree(APP / "components", gen / "components", ignore=shutil.ignore_patterns("__pycache__"))
    esphome = env("ESPH_ESPHOME")
    run([esphome, "-m", "esphome", "compile", "--only-generate", gen / "esphome.yaml"],
        env={**os.environ, "ESPHOME_DATA_DIR": str(gen / "data")})
    src = next((gen / "data" / "build").glob("*/src"))
    lib = Path(run([esphome, "-c", "import esphome, os; print(os.path.dirname(esphome.__file__))"]).strip())
    e = src / "esphome"
    for f in DROP:
        (e / f).unlink(missing_ok=True)
    for f in ["lwip_raw_common_impl", "lwip_raw_tcp_impl", "lwip_raw_udp_impl"]:   # (host builds leave them out)
        shutil.copy(lib / "components" / "socket" / f"{f}.cpp", e / "components" / "socket")
    for f, a, b in EDITS:
        t = (e / f).read_text()
        if a not in t:
            sys.exit(f"build_port: ESPHome's {f} has changed: no {a!r}")
        (e / f).write_text(t.replace(a, b))
    shutil.copy(PORT / "platform" / "wake_host.h", e / "core" / "wake" / "wake_host.h")
    return src


def build(kind):
    src = generate()
    if kind == "native":               # (two checks of a layout in 32-bit pointers)
        h = src / "esphome/components/socket/lwip_raw_tcp_impl.h"
        h.write_text(re.sub(r"^static_assert\(sizeof\(LWIPRaw.*?\);$", "", h.read_text(), flags=re.M | re.S))
    out = OUT / kind
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    lwip = env("ESPH_LWIP") / "src"
    # the time stamp ESPHome shows Home Assistant is the build's; nothing of the machine that built it goes in
    inc = [f"-I{src}", f"-I{APP}", f"-I{PORT / 'lwip'}", f"-I{lwip / 'include'}"]
    common = ["-ffunction-sections", "-fdata-sections", "-w"]
    cxx = ["-std=gnu++20", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-fno-use-cxa-atexit",
           "-DUSE_HOST", "-DESPHOME_LOGGER_UART_NAME=\"-\"", "-DESPHOME_LOG_LEVEL=3", f"-ffile-prefix-map={src}=."]
    units = [*sorted(src.rglob("*.cpp")), PORT / "platform" / "fm1_platform.cpp", PORT / "net.cpp"]
    cunits = [lwip / f for f in LWIP]
    if kind == "device":
        clang = env("FM1B_OPEN_TC") / "clang"
        nl, stl = env("ESPH_SYSROOT"), env("ESPH_STL")
        target = ["-target", "pi32v2", "-mcpu=ac791n", "-Oz", "-S", "-fno-builtin", "-D__IEEE_LITTLE_ENDIAN",
                  "-D_GNU_SOURCE", "-ffp-contract=off"]
        sysinc = ["-isystem", nl]
        cc = [clang, *target, *common, *inc]
        cxxc = [clang, "--driver-mode=g++", *target, *common, *cxx, *inc, "-nostdinc++", "-D_GLIBCXX_EXTERN_TEMPLATE=0",
                "-isystem", stl, "-isystem", stl / "arm-none-eabi" / "thumb/v7e-m+fp/hard"]
        units.append(PORT / "device" / "cxxrt.cpp")
        cunits.append(PORT / "device" / "libc.c")
        ext = ".s"
    else:
        san = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize=vptr", "-c"]
        cc, cxxc, sysinc, ext = ["cc", *san, *common, *inc], ["c++", *san, *common, *cxx, *inc], [], ".o"

    def one(u):
        for root in (src, lwip, out, APP):
            if root in u.parents:
                o = out / ("_".join(u.relative_to(root).with_suffix("").parts) + ext)
        run([*(cxxc if u.suffix == ".cpp" else cc), *sysinc, u, "-o", o])
        return o
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        objs = list(ex.map(one, [*units, *cunits]))
    if kind == "native":
        run(["ar", "rcs", out / "libesph.a", *objs])
        print(out / "libesph.a")
    else:
        # fm1-base's linker script knows no constructors: each file's is named in a table, which esph_start calls
        ctors = []
        for o in objs:
            t = o.read_text()
            m = re.search(r"\.section\s+\.init_array[^\n]*\n(?:\s*\.p2align[^\n]*\n)?\s*\.(?:word|long|4byte)\s+(\S+)[^\n]*\n", t)
            if not m:
                if ".init_array" in t:
                    sys.exit(f"build_port: {o.name}: constructors in a form not known")
                continue
            name = f"esph_ctor_{len(ctors)}"
            t = t.replace(m[0], "").replace(m[1], name) + f"\n\t.globl\t{name}\n"
            o.write_text(t)
            ctors.append(name)
        c = out / "ctors.c"
        c.write_text("".join(f"void {n}(void);\n" for n in ctors) + "void (*const esph_ctors[])(void) = {"
                     + ", ".join([*ctors, "0"]) + "};\n")
        objs.append(one(c))
        print("asm = [" + ", ".join(f'"{o.relative_to(APP)}"' for o in objs) + "]")


def main():
    kind = sys.argv[1] if len(sys.argv) > 1 else ""
    if kind not in ("device", "native"):
        sys.exit(__doc__)
    if kind == "device" and not os.environ.get("FM1B_OPEN_TC"):
        return                         # (the simulator's build)
    build(kind)


main()
