# FM-1 firmwares

Eigen firmwares voor de M-VAVE FM-1, gebouwd op [fm1-base](https://github.com/charlesvestal/fm1-base).
Alle versies, met installer en emulator: **<https://simonvanherweghe.github.io/fm1/>**

| Firmware | Wat |
| --- | --- |
| [KLINKTALS](firmwares/klinktals/docs/MANUAL.md) | Leren spelen op gehoor: pop, blues en jazz. 38 lessen, van één toon tot ii-V-I. |

![KLINKTALS](firmwares/klinktals/docs/img/overview.png)

## Hoe het werkt

- `firmwares/NAAM/`: een firmware (app.c, fm1.toml, VERSION, tests, docs). `PROJECTS.md` somt ze op.
- Elke push naar `main` bouwt de gewijzigde firmwares op GitHub met de gedeelde FM-1-builder
  ([zvenson/fm1-build](https://github.com/zvenson/fm1-build), ondertekend met build provenance) en zet ze als nieuwe
  versie X.Y.Z op de site (branch `gh-pages`). Oudere versies blijven staan.
- Installeren: open de site in Chrome of Edge (ook Chrome op Android), verbind de FM-1 met USB en kies
  "Installeer". Of op de commandoregel: `python3 base/tools/fm1_install.py NAAM-X.Y.Z.fwsc`.
- Terug naar de officiële firmware kan altijd: de bootloader van de FM-1 zit in ROM
  (<https://thefirmwarehub.com/kb/>).

## Lokaal

    git clone --recursive https://github.com/SimonVanherweghe/fm1
    tools/run_tests.sh                                   # alle firmwares in de host-simulator
    base/tools/setup_toolchain.sh --only jieli,ac79-sdk  # JieLi's toolchain (macOS: in Docker of podman)
    python3 base/tools/build.py firmwares/klinktals      # firmwares/klinktals/build/klinktals.fwsc
    python3 base/tools/fm1_install.py firmwares/klinktals/build/klinktals.fwsc
    tools/new_firmware.sh naam                           # een nieuwe firmware uit fm1-base's template

MPL-2.0. M-VAVE en FM-1 zijn handelsmerken van hun eigenaars; deze firmwares zijn niet verbonden aan M-VAVE.
