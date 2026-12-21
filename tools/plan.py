#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Which firmwares to build, and as which version.

A firmware's version is X.Y.Z: X.Y from firmwares/NAME/VERSION, Z the commits since VERSION last changed that touch
the firmware or fm1-base (base/). So every change to a firmware is a new version, and writing a new X.Y in VERSION
starts again at .0. A version already on the site (gh-pages: NAME/X.Y.Z/) is not built again.

    tools/plan.py [--only NAME,NAME|all] [--before SHA] [--site-ref REF]
      --only      these firmwares (a manual run); without it: the ones a push changed (--before .. HEAD)
      --before    the commit before the push (github.event.before); unknown or all zeros: every firmware
      --site-ref  the site's branch (origin/gh-pages): what is published
Prints NAME=X.Y.Z ... and, on GitHub Actions, writes list= and any= to $GITHUB_OUTPUT.
"""
import argparse
import os
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SHARED = ("base", ".gitmodules", "tools/plan.py")   # a change here rebuilds every firmware (if its version is new)


def git(*a, ok=False):
    r = subprocess.run(["git", "-C", str(ROOT), *a], capture_output=True, text=True)
    if r.returncode and not ok:
        sys.exit(f"git {' '.join(a)}: {r.stderr.strip()}")
    return r.stdout.strip() if r.returncode == 0 else None


def firmwares():
    return sorted(p.name for p in (ROOT / "firmwares").iterdir() if (p / "fm1.toml").is_file())


def version(name):
    vf = ROOT / "firmwares" / name / "VERSION"
    xy = vf.read_text().strip() if vf.is_file() else "0.1"
    parts = xy.split(".")
    if len(parts) != 2 or not all(x.isdigit() and len(x) <= 2 for x in parts):
        sys.exit(f"firmwares/{name}/VERSION: {xy!r}: write X.Y (up to two digits each)")
    anchor = git("log", "-1", "--format=%H", "--", f"firmwares/{name}/VERSION", ok=True) or ""
    rng = [f"{anchor}..HEAD"] if anchor else ["HEAD"]
    z = int(git("rev-list", "--count", *rng, "--", f"firmwares/{name}", "base") or 0)
    if z > 99:
        sys.exit(f"{name}: {z} changes since VERSION {xy}: write a new X.Y in firmwares/{name}/VERSION")
    return f"{xy}.{z}"


def changed(before):
    if not before or set(before) == {"0"} or git("cat-file", "-e", f"{before}^{{commit}}", ok=True) is None:
        return None                                      # unknown: everything
    return git("diff", "--name-only", f"{before}..HEAD").splitlines()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only")
    ap.add_argument("--before")
    ap.add_argument("--site-ref", default="origin/gh-pages")
    a = ap.parse_args()
    names = firmwares()
    if a.only and a.only != "all":
        want = [n.strip() for n in a.only.split(",") if n.strip()]
        for n in want:
            if n not in names:
                sys.exit(f"no firmware {n!r} (firmwares/: {', '.join(names)})")
        names = want
    elif not a.only:
        files = changed(a.before)
        if files is not None:
            shared = any(f == s or f.startswith(s + "/") for f in files for s in SHARED)
            names = [n for n in names if shared or any(f.startswith(f"firmwares/{n}/") for f in files)]
    out = []
    for n in names:
        shown = tomllib.loads((ROOT / "firmwares" / n / "fm1.toml").read_text()).get("name", "")
        if shown.lower() != n:
            sys.exit(f"firmwares/{n}/fm1.toml: name {shown!r}: write {n.upper()!r} (the package is named after it)")
        v = version(n)
        if git("cat-file", "-e", f"{a.site_ref}:{n}/{v}/index.html", ok=True) is not None:
            print(f"{n} {v}: already on the site", file=sys.stderr)
            continue
        out.append(f"{n}={v}")
    line = " ".join(out)
    print(line)
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a") as f:
            f.write(f"list={line}\nany={'true' if out else 'false'}\n")


if __name__ == "__main__":
    main()
