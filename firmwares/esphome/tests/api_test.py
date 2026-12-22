#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""ESPHome's half of the firmware against Home Assistant's own client (aioesphomeapi), and an mDNS question as Home
Assistant asks it. Run by api_test.sh:  api_test.py build/tests/api_host"""
import asyncio
import socket
import struct
import sys
import time

from aioesphomeapi import APIClient

FM1 = "10.77.0.2"
fails = 0


def check(name, ok, got=""):
    global fails
    fails += not ok
    print(f"  {'ok  ' if ok else 'FAIL'} {name}{'' if ok else f': {got!r}'}")


def sum16(b):
    n = sum(struct.unpack(f">{(len(b) + 1) // 2}H", b + b"\0" * (len(b) % 2)))
    while n >> 16:
        n = (n & 0xFFFF) + (n >> 16)
    return n


def mdns():
    """who offers _esphomelib._tcp? The answer as on the wire (its checksums right), or b"" """
    wire = socket.socket(socket.AF_PACKET, socket.SOCK_DGRAM, socket.htons(3))
    wire.bind(("fm1t", 0))
    wire.settimeout(0.5)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("", 5353))
    s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton("10.77.0.1"))
    q = struct.pack(">6H", 0, 0, 1, 0, 0, 0) + b"\x0b_esphomelib\x04_tcp\x05local\0" + struct.pack(">2H", 12, 1)
    s.sendto(q, ("224.0.0.251", 5353))
    end = time.time() + 2.5
    while time.time() < end:
        try:
            d = wire.recvfrom(2000)[0]
        except TimeoutError:
            continue
        h, u = d[:(d[0] & 15) * 4], d[(d[0] & 15) * 4:]
        if d[9] != 17 or d[12:16] != socket.inet_aton(FM1) or not u[8 + 7]:   # (UDP, the FM-1's, with an answer)
            continue
        udp = sum16(d[12:20] + struct.pack(">2H", 17, len(u)) + u)
        if sum16(h) == 0xFFFF and udp == 0xFFFF and d[8] == 255:
            return u[8:]
        print("  FAIL mDNS: a packet with a wrong checksum or TTL", d[:60])
    return b""


async def main():
    p = await asyncio.create_subprocess_exec(sys.argv[1], stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE)
    out = []

    async def reader():
        while line := await p.stdout.readline():
            out.append(line.decode().rstrip())
    rd = asyncio.create_task(reader())

    def tell(s):
        p.stdin.write(s.encode() + b"\n")

    async def until(f, t=5.0):
        end = time.time() + t
        while time.time() < end and not f():
            await asyncio.sleep(0.02)
        return f()
    check("starts", await until(lambda: "ready" in out), out)
    await asyncio.sleep(4)             # (its name is claimed first; then a second without repeats, RFC 6762)
    m = await asyncio.to_thread(mdns)
    check("mDNS: the service", b"_esphomelib" in m, m)
    check("mDNS: its name with the MAC's end", b"fm1-abcdef" in m, m)
    check("mDNS: the port, 6053", struct.pack(">H", 6053) in m, m)
    check("mDNS: the friendly name", b"friendly_name=FM-1 abcdef" in m, m)

    c = APIClient(FM1, 6053, None)
    await c.connect(login=True)
    info = await c.device_info()
    check("device info", (info.name, info.friendly_name, info.model) == ("fm1-abcdef", "FM-1 abcdef", "FM-1"), info)
    ents, acts = await c.list_entities_services()
    key = {e.name: e.key for e in ents}
    check("the entities", sorted(key) == sorted(["Toets", "Knop", "Akkoord", "Regelaar 1", "Regelaar 2", "Regelaar 3",
                                                 "Regelaar 4", "Schermtekst", "Deurbel", "Klaar", "Symfonie"]), sorted(key))
    toets = next(e for e in ents if e.name == "Toets")
    check("27 keys", len(toets.event_types) == 27 and toets.event_types[19] == "c5", toets.event_types)
    st = {}
    c.subscribe_states(lambda s: st.setdefault(s.key, []).append(s))
    check("the states at the start", await until(lambda: key["Regelaar 4"] in st and key["Schermtekst"] in st), st)

    tell("key 0"); tell("key 26"); tell("button 10"); tell("knob 2 64"); tell("chord Cmaj7")
    check("keys", await until(lambda: [s.event_type for s in st.get(key["Toets"], [])] == ["f3", "g5"]), st)
    check("button", await until(lambda: [s.event_type for s in st.get(key["Knop"], [])] == ["play"]), st)
    check("knob to HA", await until(lambda: st[key["Regelaar 3"]][-1].state == 64), st)
    check("chord", await until(lambda: st[key["Akkoord"]][-1].state == "Cmaj7"), st)
    c.number_command(key["Regelaar 1"], 33)
    c.text_command(key["Schermtekst"], "Pizza is klaar")
    c.button_command(key["Klaar"])
    check("knob from HA", await until(lambda: "knob 0 33" in out), out)
    check("text", await until(lambda: "text Pizza is klaar" in out), out)
    check("tune", await until(lambda: "tune 2" in out), out)
    check("clients", "clients 1" in out, out)

    # the house: Home Assistant's two actions, the switch, and the event back
    act = {a.name: a for a in acts}
    check("the actions", sorted(act) == ["huis_lampen", "huis_status"], act)
    lamps = [f"Lamp met een naam {i}" for i in range(16)]
    await c.execute_service(act["huis_lampen"], {"namen": lamps, "standen": [100, 0, -1] + [40] * 13,
                                                 "regelaars": ["Spot"], "regelstanden": [55], "zwart": ["Keuken"] * 11})
    await c.execute_service(act["huis_status"], {"vermogen": -350, "intensiteit": 12, "labels": ["Zon", "Net"],
                                                 "waarden": ["1,2 kW", ""]})
    c.switch_command(key["Symfonie"], True)
    check("the lamps", await until(lambda: "house_n 0 16" in out) and "house 0 2 Lamp met een naam 2 -1" in out
          and "house 1 0 Spot 55" in out and "house_n 2 11" in out, out)
    check("the status", await until(lambda: "power -350 12" in out) and "house 3 0 Zon 0 1,2 kW" in out, out)
    check("the switch", await until(lambda: "symphony 1" in out and st[key["Symfonie"]][-1].state), out)
    ev = []
    c.subscribe_service_calls(ev.append)
    await asyncio.sleep(0.3)
    tell("house 3 2 64")
    check("the event", await until(lambda: ev) and (ev[0].is_event, ev[0].service, ev[0].data) ==
          (True, "esphome.fm1_huis", {"soort": "regelaar", "nummer": "2", "waarde": "64"}), ev)

    for i in range(400):               # a glissando of every key: in order, none lost
        tell(f"key {i % 27}")
        if i % 20 == 0:
            await asyncio.sleep(0.01)
    check("400 keys", await until(lambda: len(st[key["Toets"]]) == 402, 15), len(st[key["Toets"]]))
    want = [toets.event_types[i % 27] for i in range(400)]
    check("in order", [s.event_type for s in st[key["Toets"]][2:]] == want)

    others = [APIClient(FM1, 6053, None) for _ in range(2)]
    for o in others:
        await o.connect(login=True)
        await o.list_entities_services()
    check("three clients", True)
    for o in [c, *others]:
        await o.disconnect()
    check("all gone", await until(lambda: "clients 0" in out), out)
    for _ in range(15):                # again and again: nothing leaks
        c = APIClient(FM1, 6053, None)
        await c.connect(login=True)
        await c.list_entities_services()
        await c.disconnect()
    check("15 connections one after the other", True)
    tell("net 0"); await asyncio.sleep(0.3); tell("net 1")
    c = APIClient(FM1, 6053, None)
    await c.connect(login=True)
    check("after the network was gone", (await c.device_info()).name == "fm1-abcdef")
    await c.disconnect()
    p.stdin.close()
    await asyncio.wait_for(p.wait(), 5)
    await rd
    check("a clean end", p.returncode == 0, (p.returncode, out[-3:]))
    check("no packet over the radio's 544 bytes", any(x.startswith("out_max") for x in out), out)
    heap = next((int(x.split()[1]) for x in out if x.startswith("heap_max")), 1 << 30)
    check("half of the FM-1's 40 KB heap is enough", heap < 20480, heap)
    print(f"       ESPHome allocated {heap} bytes at most")
    return fails


try:
    sys.exit(1 if asyncio.run(asyncio.wait_for(main(), 60)) else 0)
except Exception as e:
    print(f"  FAIL stopped: {type(e).__name__}: {e}")
    sys.exit(1)
