# ESPHOME

Your M-VAVE FM-1 as an ESPHome device in Home Assistant. Keys, buttons, knobs and chords drive your automations, and Home
Assistant puts text on the screen and plays a tune.

The **house symphony** makes music of your house. Your power use sets how intense it is, and every light that is on is a
player that listens to the others. Choose from **five symphonies**. The keys and knobs control your lights. As a trial, the
sound can also go to a **Bluetooth speaker**.

![The house on the screen](manual/img/screen-huis.png "The house symphony")
![Choosing a symphony](manual/img/screen-symfonie.png "Five symphonies")
![A text from Home Assistant](manual/img/screen-tekst.png "ESPHOME")

This is version {{VERSION}}, a trial version. You install it at your own risk, and the installer can put M-VAVE's own
firmware back. The connection with Home Assistant is not encrypted yet.

- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains the Wi-Fi, Home Assistant and the entities. Coming from 0.4 or older? The entities now have
  English names: see *Updating* there.
- [See it in the browser](emu/): only the screens and the sound, because there is no Wi-Fi there.
- [Download {{PKG}}](firmware/{{PKG}}) for the command-line installer: `python3 base/tools/fm1_install.py {{PKG}}`.
- [All versions](../), and [all firmwares](../../).
- Built on ESPHome, lwIP, fm1-base, felucca-bsp (Felucca, Leo Kuroshita, Hügelton Instruments), Henri David's Bluetooth and
  Wi-Fi stack and pi32v2-llvm (jvitkauskas). GPL-3.0; the [source code](https://github.com/SimonVanherweghe/fm1).

M-VAVE, FM-1, Home Assistant and ESPHome are trademarks of their owners. This firmware is not affiliated with any of them.
