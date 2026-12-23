#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Put freshly built firmware sites on the site (the gh-pages branch, checked out at SITE) and write its pages.

    tools/publish_site.py SITE NAME=X.Y.Z ...

For each NAME=X.Y.Z: firmwares/NAME/build/site (base/tools/make_site.py's output: installer, emulator, manual, the
package) goes to SITE/NAME/X.Y.Z/, with the pages of its own the firmware has (firmwares/NAME/site/PAGE/index.html, to
SITE/NAME/X.Y.Z/PAGE/; a button for each, its <title>), and the version, its date, commit and changes (the commit subjects since the last
version on the site) go first in SITE/NAME/versions.json. Then every page is written again from the versions.json
files: SITE/index.html (every firmware) and SITE/NAME/index.html (its versions), and fm1-base's pages of every version get
our look (restyle). With no NAME=X.Y.Z it only does the pages. Pages in English, for a phone first; commit subjects from
before the switch to English are shown as tools/changes_en.json translates them.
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


def package(version_dir):
    """the firmware's own package: m-bootloader's is in the same folder"""
    return next((p.name for p in sorted((version_dir / "firmware").glob("*.fwsc")) if not p.name.startswith("m-bootloader")), "")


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
        "package": package(dst),
    }
    versions.insert(0, entry)
    vj.write_text(json.dumps(versions, indent=1, ensure_ascii=False) + "\n")
    shot = conf(name).get("screenshot")
    if shot and (ROOT / "firmwares" / name / shot).is_file():
        shutil.copy(ROOT / "firmwares" / name / shot, site / name / "screen.png")
    print(f"site: {name} {version}")


# The look: M-VAVE's white and blue FM-1. A white body (cool white, never cream), the blue of its keys, the petrol of its
# logo for headings, its black bezel around every screen. Light and dark; every page takes its colours from here.
LIGHT = {"bg": "#ffffff", "card": "#f3f6f9", "line": "#d5dee7", "fg": "#16242f", "dim": "#546575", "key": "#4a6c8c",
         "on-key": "#ffffff", "logo": "#15485d", "link": "#335a80", "tint": "#e1eaf3", "bad": "#a3271b", "focus": "#1f6fd1"}
DARK = {"bg": "#0f161d", "card": "#18222c", "line": "#2b3946", "fg": "#e9eff5", "dim": "#9fb1c2", "key": "#8db4d8",
        "on-key": "#0f1d2a", "logo": "#b9d6e8", "link": "#9cc3e6", "tint": "#22384c", "bad": "#ff8a73", "focus": "#79adff"}


def themed(names):
    """:root's colours, light and dark: names is {CSS variable: our colour}"""
    def block(colours, scheme):
        return "{" + "".join(f"--{v}:{colours[c]};" for v, c in names.items()) + f"color-scheme:{scheme}}}"
    return (f':root,:root[data-theme="light"]{block(LIGHT, "light")}\n'
            f'@media(prefers-color-scheme:dark){{:root:not([data-theme="light"]){block(DARK, "dark")}}}\n'
            f':root[data-theme="dark"]{block(DARK, "dark")}\n')


# On every page: a bar at the top with the way back (not on the overview itself) and a line at the foot. The bar is as wide
# as the window: --nav-y and --nav-x are the body's padding, which fm1-base's pages have (LOOKS).
BLOG = "https://donebysimon.be/"
SOURCE = "https://github.com/SimonVanherweghe/fm1"
BAR_CSS = """
.fm1-nav{display:flex;flex-wrap:wrap;gap:2px 10px;align-items:center;background:#4a6c8c;color:#fff;
margin:calc(-1*var(--nav-y,0px)) calc(-1*var(--nav-x,0px)) var(--nav-y,0px);padding:6px 16px;font-size:16px;line-height:1.4}
.fm1-nav a{color:#fff;font-weight:600;text-decoration:none;padding:6px 0}
.fm1-nav a:hover{color:#fff;background:none;text-decoration:underline;text-decoration-color:currentColor}
@media(max-width:480px){.fm1-nav{font-size:15px;gap:2px 6px}}
.fm1-nav :focus-visible{outline:3px solid #fff;outline-offset:2px}.fm1-nav i{opacity:.65;font-style:normal}
.fm1-foot{display:block;max-width:none;margin:48px 0 0;padding:18px 16px 28px;border-top:1px solid var(--foot-line);
text-align:center;font-size:15px;line-height:1.5;color:var(--foot-fg)}
.fm1-foot a{color:var(--foot-link);text-decoration:underline;text-underline-offset:3px}
@media(prefers-color-scheme:dark){:root:not([data-theme="light"]) .fm1-nav{background:#223a50}}
:root[data-theme="dark"] .fm1-nav{background:#223a50}
"""
FOOT = {"foot-line": "line", "foot-fg": "dim", "foot-link": "link"}


def bar(crumbs):
    """the way back: [(name, link)], the page itself last (no link)"""
    out = [f'<a href="{link}">{html.escape(name)}</a>' for name, link in crumbs[:-1]]
    out.append(f'<span aria-current="page">{html.escape(crumbs[-1][0])}</span>')
    return f'<nav class="fm1-nav" aria-label="Breadcrumb">{"<i aria-hidden=true>/</i>".join(out)}</nav>\n'


FOOTER = (f'<footer class="fm1-foot">Made by Simon. More of what I make is on my blog, <a href="{BLOG}">donebysimon.be</a>.<br>'
          f'<a href="{SOURCE}">Source code on GitHub</a></footer>\n')


FONTS = ("Barlow-400", "Barlow-600", "BarlowSemiCondensed-700")


def css(up):
    """our own pages' style; up: the way to the site's top, where the fonts are"""
    faces = "".join(f'@font-face{{font-family:"{f.split("-")[0]}";font-weight:{f.split("-")[1]};font-display:swap;'
                    f'src:url({up}fonts/{f}.woff2)}}\n' for f in FONTS)
    return faces + themed({c: c for c in LIGHT} | FOOT) + BAR_CSS + """
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:17px/1.5 Barlow,system-ui,sans-serif}
main{max-width:760px;margin:0 auto;padding:28px 16px 64px}
h1,h2{font-family:BarlowSemiCondensed,Barlow,system-ui,sans-serif;font-weight:700;color:var(--logo);line-height:1.15}
h1{font-size:38px;letter-spacing:.01em;margin:6px 0}h2{font-size:24px;margin:0}p{margin:10px 0}
a{color:var(--link);text-underline-offset:3px}.dim{color:var(--dim)}
:focus-visible{outline:3px solid var(--focus);outline-offset:3px}
.keys{display:flex;gap:1.2%;background:#4a6c8c;border-radius:16px;padding:10px 12px;margin:20px 0 26px}
.keys i{flex:1;height:52px;border-radius:99px;background:#5b7d9e;box-shadow:0 2px 3px #2c465f;position:relative}
.keys i::after{content:"";position:absolute;left:calc(50% - 1.5px);top:28%;height:44%;width:3px;border-radius:2px;background:#2f4257}
.card{background:var(--card);border:1px solid var(--line);border-radius:22px;padding:16px;margin:14px 0;display:flex;
gap:18px;align-items:center;text-decoration:none;color:inherit}.card:hover{border-color:var(--key);background:var(--tint)}
.card img,.hero{image-rendering:pixelated;display:block;background:#0c0c0e;border:8px solid #0c0c0e;border-radius:16px}
.card img{width:112px;height:112px;flex:none}.hero{width:100%;max-width:340px;margin:18px 0}.card .dim{margin:4px 0}
.btns{display:flex;flex-wrap:wrap;gap:10px;margin:16px 0}.btn{display:inline-block;padding:11px 20px;border-radius:99px;
background:var(--tint);color:var(--link);text-decoration:none;font-weight:600}
.btn.main{background:var(--key);color:var(--on-key)}.btn:hover{box-shadow:0 0 0 2px var(--key)}
.vers{margin:36px 0 12px}.ver{border-top:1px solid var(--line);padding:14px 0}.ver ul{margin:6px 0 0;padding-left:20px}
.tag{font-size:13px;font-weight:600;background:var(--key);color:var(--on-key);border-radius:99px;padding:1px 9px;margin:0 4px}
"""


def page(title, body, up="", nav=""):
    return (f'<!doctype html><html lang="en"><head><meta charset="utf-8">'
            f'<meta name="viewport" content="width=device-width,initial-scale=1">'
            f"<title>{html.escape(title)}</title><style>{css(up)}</style></head><body>{nav}<main>{body}</main>\n{FOOTER}</body></html>\n")


# fm1-base's pages keep their own style sheet; ours goes after it, in one marked block that a later run replaces.
OVERVIEW = "FM-1 firmwares"
MARK = '<style id="fm1-look">'
INSTALLER = themed({"bg": "bg", "fg": "fg", "dim": "dim", "accent": "key", "on-accent": "on-key", "bad": "bad",
                    "focus": "focus", "logo": "logo", "link": "link"}) + "h1,h2{color:var(--logo)}a{color:var(--link)}"
LOOKS = {
    "install": INSTALLER,
    "backup": INSTALLER,
    "plotter": themed({"bg": "bg", "card": "card", "line": "line", "fg": "fg", "dim": "dim", "hi": "link", "accent": "key",
                       "on-accent": "on-key", "ok": "link", "logo": "logo"})
    + "h1,h2{color:var(--logo)}button{border-radius:99px;background:var(--accent);color:var(--on-accent)}",
    # the emulator: also the drawn FM-1 (fm1Panel's shapes, found by the fill it gives them) in white and blue
    "emu": themed({"ground": "bg", "ink": "fg", "muted": "dim", "rule": "line", "accent": "link", "teal": "key",
                   "card": "card", "bad": "bad", "focus": "focus", "logo": "logo"}) + """
body{--nav-y:28px;--nav-x:16px}
:root{--panel-lit:#e3f2ff;--panel-lit-ink:#15344f;--panel-lit-white:#e3f2ff;--panel-lit-black:#e3f2ff;
--panel-dim:#86a9c9;--panel-dim-white:#86a9c9;--panel-dim-black:#86a9c9}
h1,h2{color:var(--logo)}
.device rect[fill="#3a3d42"]{fill:#f4f6f8;stroke:#ccd6e0;stroke-width:3}.device rect[fill="#26282c"]{fill:#43627f}
.device .btnface{stroke:#38546f}.device :not(.lit):not(.dim)>.btnface,.device :not(.lit):not(.dim)>.keyface{fill:#5d80a2}
.device .knob text{fill:#15485d}.device :not(.lit):not(.knob)>text{fill:#fff}
.device circle[fill="#26282c"]{fill:#0c0c0e}
.held .btnface,.held .keyface{stroke:#12293d}.latched .btnface,.latched .keyface{stroke:#0c0c0e}
.hit:focus-visible{outline-color:#1f6fd1;box-shadow:0 0 0 6px #fff}
.start{background:rgba(255,255,255,.4)}.start button{background:#4a6c8c;color:#fff}""",
    # the manual and the version's front page
    "": themed({"paper": "bg", "sheet": "card", "rule": "line", "ink": "fg", "muted": "dim", "hot": "key", "hot-t": "tint",
                "cool": "key", "cool-t": "card", "hot-ink": "link", "logo": "logo"})
    + "body{--nav-y:32px;--nav-x:16px}h1,h2,h3,.site .home{color:var(--logo)}h2,.site,th{border-color:var(--key)}"
      "figure.shot img{background:#0c0c0e;border:8px solid #0c0c0e;border-radius:16px;box-shadow:none}",
}
LANG_BUTTON = '<button type="button" class="lang" id="lang" lang="ja">'     # (hidden, not removed: its script uses it)


PAGE_NAMES = {"install": "Install", "emu": "Emulator", "manual": "Manual", "backup": "Backup"}


def crumbs_of(rel, text):
    """the way back from a version's page (rel: NAME/X.Y.Z/index.html or NAME/X.Y.Z/PAGE/index.html)"""
    name, version, *rest = rel.parts[:-1]
    names = [OVERVIEW, conf(name).get("name", name.upper()), version]
    if rest:
        m = re.search(r"<title>(.*?)</title>", text, re.S)
        names.append(PAGE_NAMES.get(rest[-1]) or (html.unescape(m[1]) if m else rest[-1]))
    return [(n, "../" * (len(names) - 1 - i)) for i, n in enumerate(names)]


def framed(text, crumbs):
    """a page with our bar first (after its link to skip to the content) and our line at its foot, once"""
    text = re.sub(r'<nav class="fm1-nav".*?</nav>\n|<footer class="fm1-foot">.*?</footer>\n', "", text, flags=re.S)
    text = re.sub(r'<body[^>]*>\n?(?:<a class="skip".*?</a>\n)?', lambda m: m[0] + bar(crumbs), text, count=1, flags=re.S)
    head, end, tail = text.rpartition("</body>")
    return head + FOOTER + end + tail if end else text


def restyle(site):
    """fm1-base's pages, of every version on the site: our colours, bar and foot, no Japanese button (done twice is the
    same)"""
    for p in sorted(site.glob("*/*/**/index.html")):
        old = p.read_text(encoding="utf-8")
        new = re.sub(re.escape(MARK) + ".*?</style>\n", "", old, flags=re.S)
        look = LOOKS.get(p.parent.name, LOOKS[""])
        new = new.replace("</head>", f"{MARK}\n{look}\n{themed(FOOT)}{BAR_CSS}</style>\n</head>", 1)
        new = framed(new, crumbs_of(p.relative_to(site), new))
        new = new.replace(LANG_BUTTON, LANG_BUTTON[:-1] + " hidden>")
        if p.parent.name == "install" and LANG_BUTTON[:-1] + " hidden>" not in new:
            print(f"::warning::{p}: no language button found: did fm1-base's installer change?")
        if MARK not in new:
            print(f"::warning::{p}: no </head>: not in our colours")
        if new != old:
            p.write_text(new, encoding="utf-8")


def write_pages(site):
    english = json.loads((ROOT / "tools" / "changes_en.json").read_text(encoding="utf-8"))
    (site / "fonts").mkdir(exist_ok=True)
    for d in sorted(site.glob("*/*/fonts"))[-1:]:         # (from a version: every one has them, base/ may not be there)
        for f in [f"{f}.woff2" for f in FONTS] + ["OFL.txt"]:
            shutil.copy(d / f, site / "fonts" / f)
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
            ch = "".join(f"<li>{html.escape(english.get(s, s))}</li>" for s in v.get("changes", []))
            vd = v["version"]
            rows.append(
                f'<div class="ver"><b>{vd}</b>{"<span class=tag>latest</span>" if i == 0 else ""} '
                f'<span class="dim">{html.escape(v["date"])} UTC</span><br>'
                f'<a href="{vd}/install/">install</a> · <a href="{vd}/emu/">try</a> · '
                f'<a href="{vd}/firmware/{html.escape(package(site / name / vd))}">.fwsc</a>'
                f'{f"<ul>{ch}</ul>" if ch else ""}</div>')
        hero = '<img class="hero" src="screen.png" alt="">' if shot else ""
        own = "".join(f'<a class="btn" href="{latest["version"]}/{d.name}/">{html.escape(t)}</a>'
                      for d, t in own_pages(name) if (site / name / latest["version"] / d.name).is_dir())
        body = (f'<h1>{html.escape(title)}</h1>'
                f'<p class="dim">{html.escape(c.get("tagline", ""))}</p>'
                f'{hero}'
                f'<div class="btns"><a class="btn main" href="{latest["version"]}/install/">Install {latest["version"]}</a>'
                f'<a class="btn" href="{latest["version"]}/emu/">Try it in the browser</a>'
                f'<a class="btn" href="{latest["version"]}/manual/">Manual</a>{own}</div>'
                f'<p class="dim">To install: Chrome or Edge (Chrome on Android too), with the FM-1 connected by USB.</p>'
                f'<h2 class="vers">Versions</h2>{"".join(rows)}')
        (site / name / "index.html").write_text(page(title, body, "../", bar([(OVERVIEW, "../"), (title, "")])))
        card_shot = f'<img src="{name}/screen.png" alt="">' if shot else ""
        cards.append(f'<a class="card" href="{name}/">{card_shot}'
                     f'<div><h2>{html.escape(title)}</h2><div class="dim">{html.escape(c.get("tagline", ""))}</div>'
                     f'<div>Version {latest["version"]} · {html.escape(latest["date"][:10])}</div></div></a>')
    body = ('<h1>FM-1 firmwares</h1><p class="dim">Custom firmwares for the M-VAVE FM-1, built on fm1-base. Every version '
            'stays available. Install at your own risk; you can always go back to the official firmware.</p>'
            f'<div class="keys" aria-hidden="true">{"<i></i>" * 16}</div>'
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
