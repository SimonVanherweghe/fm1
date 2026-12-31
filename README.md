# FM-1 firmwares

Custom firmwares for the M-VAVE FM-1, built on [fm1-base](https://github.com/charlesvestal/fm1-base).
All versions, with installer and emulator: **<https://simonvanherweghe.github.io/fm1/>**

| Firmware | What it is |
| --- | --- |
| [KLINKTALS](firmwares/klinktals/docs/MANUAL.md) | Learn to play by ear: pop, blues and jazz. 38 lessons, from one note to ii-V-I. |
| [CHORDER](firmwares/chorder/docs/MANUAL.md) | Shows the chords of the music your phone plays, just before you hear them. |
| [PARTITUUR](firmwares/partituur/docs/MANUAL.md) | Draws the sheet music of what you play on an HP 7475A pen plotter. |
| [BEATIT](firmwares/beatit/docs/MANUAL.md) | Music from your steps and your heartbeat, with a Garmin or a heart rate strap. |
| [ESPHOME](firmwares/esphome/docs/MANUAL.md) | The FM-1 as an ESPHome device in Home Assistant, with the house symphony. |
| [BOLLETRA](firmwares/bolletra/docs/MANUAL.md) | A band for a game of bolletra: suspense, a drum roll, a fanfare, or a splash and a sad trombone. |

![KLINKTALS](firmwares/klinktals/docs/img/overview.png)

## How it works

- `firmwares/NAME/`: a firmware (app.c, fm1.toml, VERSION, tests, docs). `PROJECTS.md` lists them.
- Every push to `main` builds the firmwares it changed on GitHub with the shared FM-1 builder
  ([zvenson/fm1-build](https://github.com/zvenson/fm1-build), signed with build provenance) and puts them on the site as a
  new version X.Y.Z (branch `gh-pages`). Older versions stay available.
- To install: open the site in Chrome or Edge (also Chrome on Android), connect the FM-1 by USB and choose "Install". Or on
  the command line: `python3 base/tools/fm1_install.py NAME-X.Y.Z.fwsc`.
- You can always go back to the official firmware: the FM-1's bootloader is in ROM (<https://thefirmwarehub.com/kb/>).

## On your own computer

    git clone --recursive https://github.com/SimonVanherweghe/fm1
    tools/run_tests.sh                                   # every firmware in the host simulator
    base/tools/setup_toolchain.sh --only jieli,ac79-sdk  # JieLi's toolchain (macOS: in Docker or podman)
    python3 base/tools/build.py firmwares/klinktals      # firmwares/klinktals/build/klinktals.fwsc
    python3 base/tools/fm1_install.py firmwares/klinktals/build/klinktals.fwsc
    tools/new_firmware.sh name                           # a new firmware from fm1-base's template

MPL-2.0 (ESPHOME: GPL-3.0). M-VAVE and FM-1 are trademarks of their owners; these firmwares are not affiliated with M-VAVE.
