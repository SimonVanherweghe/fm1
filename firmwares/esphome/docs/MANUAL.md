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
| Symfonie | Schakelaar: de huissymfonie speelt |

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

## De huissymfonie

![Het huis op het scherm](img/screen-huis.png)

Je huis als muziek. **Het verbruik bepaalt hoe intens het stuk is, en elke lamp die aan is, is een muzikant.** Je kiest uit
vijf symfonieën. Met de toetsen schakel je lampen, met de regelaars dim je ze, en het scherm toont hoe je huis ervoor
staat.

### Instellen

De koppeling met jouw lampen staat in Home Assistant, niet in de firmware. Een verse installatie is dus leeg.

1. [Voeg de blueprint toe aan Home Assistant](https://my.home-assistant.io/redirect/blueprint_import/?blueprint_url=https%3A%2F%2Fgithub.com%2FSimonVanherweghe%2Ffm1%2Fblob%2Fmain%2Ffirmwares%2Fesphome%2Fhomeassistant%2Fhuissymfonie.yaml).
2. Maak er een automatisering van en kies je lampen, regelaars, verbruik en wat op het scherm komt. Wat je leeg laat,
   doet niets.
3. Bewaar. Binnen een halve minuut verschijnt het huis op de FM-1.

Je hoeft de FM-1 zelf niet te kiezen als je er maar een hebt. Later iets wisselen doe je in dezelfde automatisering; de
FM-1 volgt vanzelf.

**Met een presetbestand:** de ingevulde automatisering is gewoon tekst. Kies in de editor **Bewerken als YAML** om ze te
bewaren of te plakken. Er staan de namen van je lampen in, dus deel ze niet zomaar.

```yaml
alias: Huissymfonie
use_blueprint:
  path: SimonVanherweghe/huissymfonie.yaml
  input:
    lampen: [light.keuken, light.eettafel]       # witte toetsen, tot 16
    zwart: [light.alle_lampen, scene.film]       # zwarte toetsen, tot 11
    regelaars: [light.eettafel]                  # K1 tot K4
    verbruik: [sensor.verbruik]                  # in W of kW
    rust: 200                                    # W: de muziek is het kalmst
    storm: 5000                                  # W: de muziek is het hevigst
    status:                                      # tot 6 waarden op het scherm
      - naam: Buiten
        entiteit: weather.home
```

### Spelen

| Wat | Doet |
| --- | --- |
| PLAY | Start en stopt de symfonie. In Home Assistant is dat de schakelaar **Symfonie** |
| Witte toetsen | Elk een lamp, van links naar rechts. De toets licht op als de lamp aan is, en je hoort haar instrument |
| Zwarte toetsen | Een groep, scène of script |
| K1 tot K4 | Dimmen, of het volume van een speaker, een rolluik, een ventilator |
| PRESET draaien, of SEL | Kiest een andere symfonie |
| SELECT draaien | Toont welke lamp op welke toets zit, en welk instrument ze speelt |
| HOME | Wisselt tussen het huis en het gewone scherm, waar de toetsen en akkoorden weer de entiteiten van hierboven zijn |

![Welke lamp op welke toets](img/screen-lampen.png)

### De symfonie kiezen

![Een symfonie kiezen](img/screen-symfonie.png)

Draai aan **PRESET** of druk **SEL** terwijl het huis op het scherm staat. De muziek sterft even weg en gaat verder in de
nieuwe symfonie. De FM-1 onthoudt je keuze.

| Symfonie | Klank |
| --- | --- |
| Nachtlicht | Traag en wijd: piano, harp, strijkers en fluit |
| Uurwerk | Korte patronen op marimba en piano die langs elkaar schuiven |
| Neonstad | Synths, een stuwende bas en een drumcomputer |
| Blauwe kamer | Jazz met swing: vibrafoon, wandelende bas, e-piano en borstels |
| Winterwals | Drie tellen: speeldoos, pizzicato, orkest en bellen |

### De muziek

**Elke lamp is een muzikant.** Ze heeft in elke symfonie een eigen instrument en een eigen rol: de melodie, een antwoord
daarop, akkoorden, gebroken akkoorden, de bas of de drums. Draai aan SELECT om te zien welke lamp wat speelt. Gaat een lamp
aan, dan komt haar muzikant erbij met een loopje. Gaat ze uit, dan valt hij weg. Hoe feller de lamp, hoe luider.

De muzikanten luisteren naar elkaar:

- De melodie wordt gemaakt door alle lampen die aan zijn. Een andere combinatie geeft dus een andere melodie.
- Zijn er twee lampen met de melodie, dan wisselen ze af, spelen ze samen, of volgt de ene de andere in canon.
- Een lamp met een antwoord wacht op een stilte en herhaalt dan het einde van de melodie.
- Verandert er niets in huis, dan verandert de melodie toch stukje bij beetje. Ook de akkoorden en de toonaard wisselen.

Een witte balk boven een toets toont dat die lamp nu speelt. Zijn er veel lampen aan, dan spelen ze om beurten. Is alles
donker, dan speelt het huis zelf zacht verder.

Het verbruik bepaalt het tempo, hoe open de klank is, hoeveel muzikanten tegelijk spelen, en welk deel speelt:

| Deel | Intensiteit | Klank |
| --- | --- | --- |
| I Nachtstuk | tot 25 % | Weinig muzikanten, veel ruimte |
| II Andante | tot 55 % | Een rustig ensemble |
| III Allegro | tot 80 % | Drukkere melodie en ritme |
| IV Storm | vanaf 80 % | Bijna iedereen speelt, met volle drums of pauken |

Een nieuw deel begint altijd bij het begin van een zin, dus tot twintig seconden na de verandering. Komt de FM-1 rekenkracht
tekort, bijvoorbeeld samen met een Bluetooth-speaker, dan laat hij zelf enkele noten weg.

### Privé

De namen en standen van je lampen komen over je wifi en blijven enkel in het geheugen tot je de FM-1 uitzet. Ze staan
niet in de firmware en worden niet bewaard. Omdat de verbinding niet versleuteld is, kan wie op je wifi zit ze wel zien.

## Op een Bluetooth-speaker

![Een speaker verbonden](img/screen-speaker.png)

Het geluid van de FM-1 kan naar een Bluetooth-speaker of koptelefoon, terwijl de wifi en Home Assistant verbonden
blijven. **Dit is een proef:** wifi en Bluetooth delen een antenne, en samen zijn ze nog niet op een echte FM-1 getest.
Het geluid kan dus haperen, of de verbinding met Home Assistant kan even wegvallen.

1. Zet de speaker in koppelstand. Hoe dat moet, staat in zijn handleiding.
2. Druk **GLO** voor de netwerken en nog eens **GLO** voor de speakers. Na enkele seconden staan ze in de lijst.
3. Kies de jouwe met **SELECT** en druk **SEL**. De eerste keer kan dat een halve minuut duren.
4. Staat er **Speelt op de speaker**, druk dan **HOME** en start de symfonie met PLAY.

| Wat | Doet |
| --- | --- |
| SEL op de speaker die speelt | Verbreekt de verbinding |
| OCT- | Vergeet de speaker |
| BT naast de naam bovenaan | Het geluid gaat naar de speaker. In rood: hij is weggevallen en de FM-1 probeert opnieuw |

- Zolang de speaker speelt, zwijgt de FM-1 zelf. MASTER regelt ook het volume op de speaker.
- Je hoort alles tot een halve seconde later. Voor de symfonie is dat prima, om zelf op te spelen niet.
- De FM-1 onthoudt vier speakers, maar verbindt na het opstarten niet vanzelf. Zo neemt hij je speaker niet over.
  Druk twee keer GLO en dan SEL; de laatste speaker staat bovenaan.
- Valt de speaker weg, dan probeert de FM-1 het ruim twee minuten opnieuw. Daarna gaat Bluetooth uit.
- Een speaker die enkel via wifi werkt, lukt niet.
- Hapert het? Zet de FM-1 dichter bij de speaker en bij je router. Helpt dat niet, verbreek dan de speaker: dan is de
  antenne weer helemaal voor de wifi.

## Goed om te weten

- **De verbinding met Home Assistant is nog niet versleuteld.** Wie op je wifi zit, kan meelezen en de FM-1 bedienen.
  Gebruik hem dus op je thuisnetwerk, en niet voor iets als een deurslot of een alarm.
- Bluetooth MIDI staat uit in deze firmware. Bluetooth dient enkel voor een speaker, en staat uit zolang er geen is.
- Na het opstarten staan de regelaars op 0, is de tekst leeg en speelt de symfonie niet.
- Staat er een Schermtekst, dan komt die in de plaats van het verbruik en de status. Maak hem leeg om het huis weer te zien.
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
