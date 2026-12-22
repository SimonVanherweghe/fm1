# BEATIT

BEATit makes music from your body on the M-VAVE FM-1. A Garmin watch in Virtual Run or a heart rate strap connects over
Bluetooth: your steps set the tempo, and your heart rate how many layers play.

![While running](manual/img/screen-lopen.png "BEATIT")

This is version {{VERSION}}. You install it at your own risk, and the installer can put M-VAVE's own firmware back.

- [Try it in the browser](emu/), with sound. Press REC for the demo: a simulated runner.
- [Install](install/) it from Chrome or Edge, with the FM-1 connected by USB.
- The [Manual](manual/) explains connecting and the buttons.
- [Download {{PKG}}](firmware/{{PKG}}) for the command-line installer: `python3 base/tools/fm1_install.py {{PKG}}`.
- [All versions](../), and [all firmwares](../../).
- Built on fm1-base, felucca-bsp (Felucca, Leo Kuroshita, Hügelton Instruments) and Optimist's Bluetooth stack (Henri
  David). MPL-2.0.

M-VAVE, FM-1, Garmin and Coospo are trademarks of their owners. BEATIT is not affiliated with any of them.
