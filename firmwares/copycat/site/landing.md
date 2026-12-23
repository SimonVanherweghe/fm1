# Copycat

Copycat copies a lead sound from the music your phone plays. Connect the phone to the M-VAVE FM-1 with USB-C, play a
song, and press REC when you hear a lead you like. The FM-1 finds the note, builds a synth sound like it, checks its copy
against the original, and puts it on the keys for you to play on.

![Copycat listening, copying, and showing how alike the copy is](manual/img/overview.png "Copycat")

This is version {{VERSION}}. You install it at your own risk, and the installer can put M-VAVE's own firmware back.

- [Try it in the browser](emu/), with sound: press PLAY for the demo, then REC. It runs the same code as the FM-1.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains the screens, the knobs and which sounds it copies well.
- [Download {{PKG}}](firmware/{{PKG}}) for the command-line installer: `python3 base/tools/fm1_install.py {{PKG}}`.
- [All versions](../), and [all firmwares](../../).
- Built on fm1-base and felucca-bsp (Felucca, Leo Kuroshita, Hügelton Instruments). MPL-2.0.

M-VAVE and FM-1 are trademarks of their owners. Copycat is not affiliated with M-VAVE.
