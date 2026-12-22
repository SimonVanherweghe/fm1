#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Put freshly built firmware sites on the site (the gh-pages branch, checked out at SITE) and write its pages.

    tools/publish_site.py SITE NAME=X.Y.Z ...

For each NAME=X.Y.Z: firmwares/NAME/build/site (base/tools/make_site.py's output: installer, emulator, manual, the
package) goes to SITE/NAME/X.Y.Z/, with the pages of its own the firmware has (firmwares/NAME/site/PAGE/index.html, to
SITE/NAME/X.Y.Z/PAGE/; a button for each, its <title>), and the version, its date, commit and changes (the commit subjects since the last
version on the site) go first in SITE/NAME/versions.json. Then every page is written again from the versions.json
files: SITE/index.html (every firmware) and SITE/NAME/index.html (its versions), and fm1-base's pages of every version get
our look (restyle). With no NAME=X.Y.Z it only does the pages. Pages in Dutch, for a phone first.
"""
import datetime
import html
import json
import re
import shutil
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEEP_LOG = 12                                            # changes listed for one version, at most


def git(*a):
    r = subprocess.run(["git", "-C", str(ROOT), *a], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else None


def conf(name):
    p = ROOT / "firmwares" / name / "fm1.toml"
    return tomllib.loads(p.read_text()) if p.is_file() else {}


def changes(name, since):
    paths = ["--", f"firmwares/{name}", "base"]
    if since and git("cat-file", "-e", f"{since}^{{commit}}") is not None:
        out = git("log", "--format=%s", f"{since}..HEAD", *paths)
    else:
        out = git("log", "--format=%s", "-n", str(KEEP_LOG), "HEAD", *paths)
    return [s for s in (out or "").splitlines() if s][:KEEP_LOG]


def own_pages(name):
    """the firmware's own pages: [(folder, title)]"""
    out = []
    for p in sorted((ROOT / "firmwares" / name / "site").glob("*/index.html")):
        m = re.search(r"<title>(.*?)</title>", p.read_text())
        out.append((p.parent, html.unescape(m[1]) if m else p.parent.name))
    return out


def add(site, name, version):
    src = ROOT / "firmwares" / name / "build" / "site"
    if not (src / "install" / "index.html").is_file():
        sys.exit(f"{src}: no site (base/tools/make_site.py firmwares/{name} ...)")
    dst = site / name / version
    if dst.exists():
        shutil.rmtree(dst)
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(src, dst)
    for d, _ in own_pages(name):
        shutil.copytree(d, dst / d.name, dirs_exist_ok=True)
    vj = site / name / "versions.json"
    versions = json.loads(vj.read_text()) if vj.is_file() else []
    versions = [v for v in versions if v["version"] != version]
    head = git("rev-parse", "HEAD") or ""
    entry = {
        "version": version,
        "date": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M"),
        "commit": head,
        "changes": changes(name, versions[0]["commit"] if versions else None),
        "package": next((p.name for p in (dst / "firmware").glob("*.fwsc")), ""),
    }
    versions.insert(0, entry)
    vj.write_text(json.dumps(versions, indent=1, ensure_ascii=False) + "\n")
    shot = conf(name).get("screenshot")
    if shot and (ROOT / "firmwares" / name / shot).is_file():
        shutil.copy(ROOT / "firmwares" / name / shot, site / name / "screen.png")
    print(f"site: {name} {version}")


CSS = """
:root{color-scheme:dark;--bg:#111;--card:#1c1c1c;--line:#2c2c2c;--fg:#eee;--dim:#999;--hi:#f5a623}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.45 system-ui,sans-serif}
main{max-width:720px;margin:0 auto;padding:20px 16px 60px}h1{font-size:28px;margin:8px 0 4px}h2{font-size:20px;margin:0}
a{color:var(--hi)}.dim{color:var(--dim)}.card{background:var(--card);border:1px solid var(--line);border-radius:14px;
padding:14px;margin:14px 0;display:flex;gap:14px;align-items:flex-start;text-decoration:none;color:inherit}
.card img{width:96px;height:96px;border-radius:8px;image-rendering:pixelated;flex:none}
.btns{display:flex;flex-wrap:wrap;gap:8px;margin:12px 0}.btn{display:inline-block;padding:12px 16px;border-radius:10px;
background:var(--line);color:var(--fg);text-decoration:none;font-weight:600}.btn.main{background:var(--hi);color:#111}
.hero{width:100%;max-width:360px;border-radius:12px;image-rendering:pixelated;display:block;margin:12px 0}
.ver{border-top:1px solid var(--line);padding:12px 0}.ver ul{margin:6px 0 0;padding-left:20px}
.tag{font-size:12px;background:var(--hi);color:#111;border-radius:6px;padding:1px 6px;margin-left:6px;vertical-align:2px}
"""


def page(title, body):
    return (f'<!doctype html><html lang="nl"><head><meta charset="utf-8">'
            f'<meta name="viewport" content="width=device-width,initial-scale=1">'
            f"<title>{html.escape(title)}</title><style>{CSS}</style></head><body><main>{body}</main></body></html>\n")


# fm1-base's pages (installer, emulator, manual, front page) are cream and brown: the same shades in neutral grey
NEUTRAL = {
    "#faf4e8": "#ffffff", "#fffaf1": "#f5f5f5", "#e6dccb": "#dddddd", "#48392f": "#1f1f1f",   # light
    "#6e5c4b": "#5c5c5c", "#725f4c": "#5c5c5c",
    "#1c1814": "#111111", "#26201b": "#1c1c1c", "#3a322a": "#2c2c2c", "#f2e8d8": "#eeeeee",   # dark
    "#b3a28e": "#a6a6a6",
    "#fbf8f1": "#ffffff", "#efe9dc": "#f2f2f2", "#ddd4c2": "#dddddd", "#f5e4b8": "#f2f2f2",   # manual, front page
}
LANG_BUTTON = '<button type="button" class="lang" id="lang" lang="ja">'     # (hidden, not removed: its script uses it)


def restyle(site):
    """fm1-base's pages, of every version on the site: neutral colours, no Japanese button (done twice is the same)"""
    for p in sorted(site.glob("*/*/**/index.html")):
        old = p.read_text(encoding="utf-8")
        new = re.sub("|".join(NEUTRAL), lambda m: NEUTRAL[m[0].lower()], old, flags=re.I)
        new = new.replace(LANG_BUTTON, LANG_BUTTON[:-1] + " hidden>")
        if p.parent.name == "install" and LANG_BUTTON[:-1] + " hidden>" not in new:
            print(f"::warning::{p}: no language button found: did fm1-base's installer change?")
        if new != old:
            p.write_text(new, encoding="utf-8")


def write_pages(site):
    names = sorted(p.parent.name for p in site.glob("*/versions.json"))
    cards = []
    for name in names:
        c = conf(name)
        versions = json.loads((site / name / "versions.json").read_text())
        if not versions:
            continue
        latest = versions[0]
        title = c.get("name", name.upper())
        shot = '<img src="screen.png" alt="">' if (site / name / "screen.png").is_file() else ""
        rows = []
        for i, v in enumerate(versions):
            ch = "".join(f"<li>{html.escape(s)}</li>" for s in v.get("changes", []))
            vd = v["version"]
            rows.append(
                f'<div class="ver"><b>{vd}</b>{"<span class=tag>nieuwst</span>" if i == 0 else ""} '
                f'<span class="dim">{html.escape(v["date"])} UTC</span><br>'
                f'<a href="{vd}/install/">installeer</a> · <a href="{vd}/emu/">probeer</a> · '
                f'<a href="{vd}/firmware/{html.escape(v.get("package", ""))}">.fwsc</a>'
                f'{f"<ul>{ch}</ul>" if ch else ""}</div>')
        hero = '<img class="hero" src="screen.png" alt="">' if shot else ""
        own = "".join(f'<a class="btn" href="{latest["version"]}/{d.name}/">{html.escape(t)}</a>'
                      for d, t in own_pages(name) if (site / name / latest["version"] / d.name).is_dir())
        body = (f'<p><a href="../">← alle firmwares</a></p><h1>{html.escape(title)}</h1>'
                f'<p class="dim">{html.escape(c.get("tagline", ""))}</p>'
                f'{hero}'
                f'<div class="btns"><a class="btn main" href="{latest["version"]}/install/">Installeer {latest["version"]}</a>'
                f'<a class="btn" href="{latest["version"]}/emu/">Probeer in de browser</a>'
                f'<a class="btn" href="{latest["version"]}/manual/">Handleiding</a>{own}</div>'
                f'<p class="dim">Installeren: Chrome of Edge (ook Chrome op Android), de FM-1 met USB verbonden.</p>'
                f'<h2>Versies</h2>{"".join(rows)}')
        (site / name / "index.html").write_text(page(title, body))
        card_shot = f'<img src="{name}/screen.png" alt="">' if shot else ""
        cards.append(f'<a class="card" href="{name}/">{card_shot}'
                     f'<div><h2>{html.escape(title)}</h2><div class="dim">{html.escape(c.get("tagline", ""))}</div>'
                     f'<div>versie {latest["version"]} · {html.escape(latest["date"][:10])}</div></div></a>')
    body = ('<h1>FM-1 firmwares</h1><p class="dim">Eigen firmwares voor de M-VAVE FM-1, gebouwd op fm1-base. '
            'Elke versie blijft beschikbaar. Installeren op eigen risico; de officiële firmware kan altijd terug.</p>'
            + "".join(cards))
    (site / "index.html").write_text(page("FM-1 firmwares", body))
    (site / ".nojekyll").write_text("")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    site = Path(sys.argv[1])
    site.mkdir(parents=True, exist_ok=True)
    for arg in sys.argv[2:]:
        name, _, version = arg.partition("=")
        add(site, name, version)
    restyle(site)
    write_pages(site)


if __name__ == "__main__":
    main()
