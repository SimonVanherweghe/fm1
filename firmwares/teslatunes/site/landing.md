# TESLATUNES

Your Tesla makes the music, on the M-VAVE FM-1. Over Bluetooth the car's speed sets the tempo and the layers, its power opens
up the sound, and braking drops the beat. Parked, the keys flash the car's lights and sound its horn.

![On the motorway](manual/img/screen-drive.png "TESLATUNES")

This is version {{VERSION}}, not yet tested in a real car. You install it at your own risk, and the installer can put
M-VAVE's own firmware back.

- [Try it in the browser](emu/), with sound. Press REC for the demo: a ride through town and onto the motorway.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains connecting your car, the key it asks for, and the buttons.
- [Download {{PKG}}](firmware/{{PKG}}) for the command-line installer: `python3 base/tools/fm1_install.py {{PKG}}`.
- [All versions](../), and [all firmwares](../../).
- Built on fm1-base, felucca-bsp (Felucca, Leo Kuroshita, Hügelton Instruments), Optimist's Bluetooth stack (Henri David)
  and micro-ecc (Kenneth MacKay). MPL-2.0.

M-VAVE, FM-1, Tesla and Model Y are trademarks of their owners. TESLATUNES is not affiliated with any of them.
