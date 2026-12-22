# ESPHome: handleiding

Met deze firmware is je M-VAVE FM-1 een ESPHome-apparaat. Home Assistant vindt hem vanzelf op je wifi. **De toetsen,
knoppen, regelaars en akkoorden worden entiteiten** waar je automatiseringen op maakt, en Home Assistant zet tekst op het
scherm, verdraait de regelaars en speelt een deuntje.

![Een tekst van Home Assistant](img/screen-tekst.png)

Dit is een **proefversie**. Ze is getest in een simulator en met de software waarmee Home Assistant met ESPHome praat.

## Op je wifi

![De netwerken in de buurt](img/screen-netwerken.png)

1. Druk **GLO**. Na enkele seconden staan de netwerken in de lijst.
2. Kies het jouwe met **SELECT** en druk **SEL**.
3. Typ het wachtwoord op de toetsen. Het scherm toont welke toets welk teken is. **SEL** wisselt tussen kleine letters,
   hoofdletters, cijfers en leestekens. **OCT-** wist het laatste teken.
4. Druk **PLAY**.

![Het wachtwoord typen](img/screen-wachtwoord.png)

De FM-1 onthoudt het netwerk en verbindt er de volgende keer vanzelf mee. Het wachtwoord zelf bewaart hij niet, enkel de
sleutel die eruit berekend is, en die blijft op je FM-1. Het netwerk moet 2,4 GHz zijn, met WPA2.

## In Home Assistant

Zodra de FM-1 op je wifi zit, toont hij zijn adres.

![Klaar om toe te voegen](img/screen-verbonden.png)

1. Ga in Home Assistant naar **Instellingen > Apparaten en diensten**. Daar staat de FM-1 bij de gevonden apparaten.
2. Klik **Toevoegen**. Staat hij er niet, kies dan zelf de integratie **ESPHome** en geef het adres op het scherm in,
   met poort 6053.
3. Rechtsboven op de FM-1 staat nu **Home Assistant**, en PLAY licht op.

| Entiteit | Wat |
| --- | --- |
| Toets | Gebeurtenis bij elke toets, met de noot: `f3` tot `g5` |
| Knop | Gebeurtenis bij elke knop: `play`, `rec`, `sel`, `arp`, `oct+` ... Alle knoppen behalve GLO |
| Akkoord | Het akkoord dat je vasthoudt: `Cmaj7`, `Am`, `G7` ... Leeg als je loslaat |
| Regelaar 1 tot 4 | K1 tot K4, van 0 tot 100. Ze werken in de twee richtingen |
| Schermtekst | Wat op het scherm staat, tot 120 tekens. Leegmaken wist het |
| Deurbel, Klaar | Speelt een deuntje op de FM-1 |

Een voorbeeld: speel een C-akkoord en de lamp gaat aan.

```yaml
triggers:
  - trigger: state
    entity_id: sensor.fm_1_akkoord     # zoek de juiste naam bij het apparaat
    to: "C"
actions:
  - action: light.turn_on
    target:
      entity_id: light.woonkamer
```

## Goed om te weten

- **De verbinding met Home Assistant is nog niet versleuteld.** Wie op je wifi zit, kan meelezen en de FM-1 bedienen.
  Gebruik hem dus op je thuisnetwerk, en niet voor iets als een deurslot of een alarm.
- Bluetooth MIDI staat uit in deze firmware: de radio is er voor de wifi.
- Na het opstarten staan de regelaars op 0 en is de tekst leeg.
- Updaten doe je met de installer, niet vanuit Home Assistant of het ESPHome-dashboard.
- De toetsen klinken zacht mee. Het volume regel je met MASTER.

## Zelf aanpassen

De namen, de entiteiten en de rest staan in `firmwares/esphome/esphome.yaml`, een gewoon ESPHome-bestand. Na een
wijziging bouwt GitHub de firmware opnieuw. Veel onderdelen van ESPHome die geen eigen hardware nodig hebben zouden moeten
werken, maar getest is enkel wat hier staat. Zet nooit een wachtwoord of sleutel in dat bestand, want het is openbaar.

## Licentie

ESPHome is GPL-3.0, en dus deze firmware als geheel ook. De broncode staat op
[GitHub](https://github.com/SimonVanherweghe/fm1/tree/main/firmwares/esphome). lwIP is van het Swedish Institute of
Computer Science (Adam Dunkels en anderen), onder een BSD-licentie; de tekst staat in
[port/lwip/COPYING](https://github.com/SimonVanherweghe/fm1/blob/main/firmwares/esphome/port/lwip/COPYING).
