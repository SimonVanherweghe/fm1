# ESPHOME

Je M-VAVE FM-1 als ESPHome-apparaat in Home Assistant. Toetsen, knoppen, regelaars en akkoorden sturen je
automatiseringen aan, en Home Assistant zet tekst op het scherm en speelt een deuntje.

De **huissymfonie** maakt muziek van je huis. Je verbruik bepaalt hoe intens ze is, en elke lamp die aan is, is een muzikant
die naar de andere luistert. Nieuw: kies uit **vijf symfonieën**. De toetsen en regelaars bedienen je lampen. Op proef: het geluid gaat ook naar een **Bluetooth-speaker**.

![Het huis op het scherm](manual/img/screen-huis.png "Huissymfonie")
![Een symfonie kiezen](manual/img/screen-symfonie.png "Vijf symfonieën")
![Een tekst van Home Assistant](manual/img/screen-tekst.png "ESPHOME")

Dit is versie {{VERSION}}, een proefversie. Installeren is op eigen risico; de installer kan de firmware van M-VAVE
terugzetten. De verbinding met Home Assistant is nog niet versleuteld.

- [Installeer](install/) het vanuit Chrome of Edge, met de FM-1 via USB verbonden.
- De [Handleiding](manual/) legt de wifi, Home Assistant en de entiteiten uit.
- [Bekijk het in de browser](emu/): enkel de schermen en de klank, want daar is geen wifi.
- [Download {{PKG}}](firmware/{{PKG}}) voor de installer op de commandoregel: `python3 base/tools/fm1_install.py {{PKG}}`.
- [Alle versies](../), en [alle firmwares](../../).
- Gebouwd op ESPHome, lwIP, fm1-base, felucca-bsp (Felucca, Leo Kuroshita, Hügelton Instruments), de Bluetooth- en
  wifi-stack van Henri David en pi32v2-llvm (jvitkauskas). GPL-3.0; de [broncode](https://github.com/SimonVanherweghe/fm1).

M-VAVE, FM-1, Home Assistant en ESPHome zijn (handels)merken van hun eigenaars. Deze firmware is aan geen van hen verbonden.
