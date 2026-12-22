# Firmwares

Every firmware in this repository: its folder, its identity (`id_prefix`, each one its own), and what it is. A request
that names none of them is about the one whose description fits; ask when two could.

| Firmware | Folder | Identity | What it is |
| --- | --- | --- | --- |
| KLINKTALS | `firmwares/klinktals` | `FM-1_73` | Leren spelen op gehoor, pop, blues en jazz: de FM-1 speelt een toon, hook, baslijn of akkoord, jij speelt het na. 38 lessen in 8 reeksen (lessons.h), theoriepagina's, vrij spelen met akkoordnamen. Elektrische piano (2-op FM). |
| CHORDER | `firmwares/chorder` | `FM-1_74` | Akkoorden herkennen: een telefoon speelt muziek af via USB-C, de FM-1 toont het akkoord van nu en het volgende (de muziek wacht 1,45 s in een delay). Meespelen (MAGIC-toetsen, BAND), akkoordenblad met replay, demo. Schermen en handleiding in het Engels. De herkenning zit in detect.h. |
| PARTITUUR | `firmwares/partituur` | `FM-1_75` | Tekent wat je speelt als partituur op een HP 7475A penplotter, tel na tel, op een metronoom. Notenschrift in score.h, HP-GL en verbinding in plotter.h, USB-serieel-adapter in usbser.h (test: tests/usbser_test.py), computerpagina in site/plotter/. |
| BEATIT | `firmwares/beatit` | `FM-1_76` | Muziek op je lichaam: een Garmin in Virtual Run of een hartslagband (Coospo) via Bluetooth; stappen per minuut bepalen het tempo, hartslag de lagen. Vier stijlen, demo-loper. Band in groove.h, verbinding en waarden in sensors.h, Bluetooth-client in sensor_gattc.c (via een eigen ble_stack.c; test: tests/gattc_test.sh). |
| ESPHOME | `firmwares/esphome` | `FM-1_77` | De FM-1 als ESPHome-apparaat in Home Assistant: toetsen, knoppen, akkoorden en regelaars als entiteiten, tekst op het scherm, deuntjes. De huissymfonie (house.h; de muziek in music.h): verbruik = intensiteit, elke lamp een instrument, vijf symfonieën te kiezen met PRESET, toetsen en regelaars bedienen lampen, status op het scherm; geluid naar een Bluetooth-speaker naast de wifi (speaker.h, proef); de koppeling met entiteiten zit in de blueprint homeassistant/huissymfonie.yaml, nooit in de firmware. De echte ESPHome (esphome.yaml, components/fm1), met lwIP op de eigen wifi-stack (wifi_ip.c); port/build_port.py maakt er de FM-1-versie van, toolchain.sh haalt de open C++20-compiler. Test met de client van Home Assistant: tests/api_test.sh. GPL-3.0. |
