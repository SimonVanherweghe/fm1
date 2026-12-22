# FM-1 firmwares (Simon)

Custom firmwares for the M-VAVE FM-1, on fm1-base (`base/`, a git submodule; its README is the platform's manual).
Each firmware is a folder in `firmwares/`; `PROJECTS.md` says which is which. Simon writes in Dutch: answer in Dutch.
Everything a user sees is in English: screens, manuals, the site, commit subjects (ASCII on screen: the fonts have no
accents).

## Which firmware

A request names one (KLINKTALS, ...) or fits one's description in `PROJECTS.md`. When two could fit, ask. A new
firmware: `tools/new_firmware.sh NAME`, then its line in `PROJECTS.md`.

## Work

- Build and test in the host simulator (no JieLi toolchain needed): `tools/run_tests.sh [NAME]`. Every change keeps it
  passing; a new feature gets a line in the firmware's `tests/*.txt` (`expect`, `shot`; base/host/plat_host.c lists
  the commands).
- Look at the screen: `python3 base/tools/build.py firmwares/NAME --host`, then
  `firmwares/NAME/build/host/NAME_host firmwares/NAME/tests/screens.txt firmwares/NAME/docs/img` makes the docs'
  screenshots; view them before pushing a UI change.
- Commit subjects start with the firmware's name (`klinktals: lesson 2.3 easier`): they are the changelog on the
  site. Base updates: `base: ...`.
- Push to `main`. `.github/workflows/build.yml` builds the firmwares a push changed with the shared FM-1 builder,
  as version X.Y.Z (X.Y in `firmwares/NAME/VERSION`, Z counted by `tools/plan.py`), and publishes each version on
  <https://simonvanherweghe.github.io/fm1/>: installer (Chrome/Edge, also on Android), emulator, manual. Tell Simon
  the version to expect; a build takes about 10 minutes.
- Bump X.Y in VERSION for a big change, or when Z nears 99.
- `name` in a firmware's fm1.toml is its folder name in capitals (the package is `NAME-X.Y.Z.fwsc`).

## Things not checked by the simulator

The device's CPU time in `app_render`, its RAM and its stack: the build checks stack and size; keep voices and DSP
modest, and say so when a change adds load. Simon tests on the device.
