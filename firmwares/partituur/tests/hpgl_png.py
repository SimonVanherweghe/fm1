#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The HP-GL the simulated plotter got ($PARTITUUR_OUT), drawn as a 0.3 mm pen would: one PNG a sheet.

    tests/hpgl_png.py FILE.hpgl OUT.png [X0 Y0 X1 Y1]     (plotter units: a part, larger)

It fails on anything PARTITUUR should not send: an unknown instruction, a point off the paper."""
import re
import sys

from PIL import Image, ImageDraw

COL = {1: (20, 30, 90), 2: (150, 20, 20)}


def main():
    src, out = sys.argv[1:3]
    box = [int(v) for v in sys.argv[3:7]] or None
    text = open(src).read()
    W, H = (16158, 11040) if any(int(v) > 11040 for v in re.findall(r"PA(\d+)", text)) else (11040, 7721)
    x0, y0, x1, y1 = box or (0, 0, W, H)
    k = 0.8 if box else 0.18
    sheets, down, rel, pen, x, y, ups = [], False, False, 0, 0, 0, 0

    def new():
        im = Image.new("RGB", (int((x1 - x0) * k), int((y1 - y0) * k)), (250, 248, 240))
        sheets.append((im, ImageDraw.Draw(im)))
    new()
    drawn = False
    travel = 0.0
    for ins in text.split(";"):
        ins = ins.strip()
        if not ins:
            continue
        op, arg = ins[:2], [int(v) for v in ins[2:].split(",") if v]
        if op == "PU":
            ups += down
            down = False
        elif op == "PD":
            down = True
        elif op == "SP":
            pen = arg[0]
            if pen == 0 and drawn:
                new()
                drawn = False
        elif op in ("PA", "PR"):
            rel = op == "PR"
            assert len(arg) % 2 == 0, ins
            for a, b in zip(arg[::2], arg[1::2]):
                nx, ny = (x + a, y + b) if rel else (a, b)
                assert 0 <= nx <= W and 0 <= ny <= H, f"off the paper: {nx},{ny}"
                travel += ((nx - x) ** 2 + (ny - y) ** 2) ** .5
                if down:
                    assert pen, "no pen"
                    drawn = True
                    p = [((x - x0) * k, (y1 - y) * k), ((nx - x0) * k, (y1 - ny) * k)]
                    w = max(1, round(12 * k))
                    d = sheets[-1][1]
                    d.line(p, fill=COL[pen], width=w)
                    if w > 3:
                        for q in p:
                            d.ellipse([q[0] - w / 2, q[1] - w / 2, q[0] + w / 2, q[1] + w / 2], fill=COL[pen])
                x, y = nx, ny
        elif op not in ("IN", "VS"):
            raise SystemExit(f"unknown: {ins!r}")
    if not drawn and len(sheets) > 1:
        sheets.pop()
    for i, (im, _) in enumerate(sheets):
        im.save(out if not i else out.replace(".png", f"-{i + 1}.png"))
    print(f"{len(sheets)} sheet(s), {len(text)} bytes, {ups} pen lifts, {travel / 40000:.1f} m")


if __name__ == "__main__":
    main()
