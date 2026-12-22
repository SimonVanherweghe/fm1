# BEATit: handleiding

BEATit maakt muziek op je lichaam. Je Garmin-horloge of hartslagband stuurt via Bluetooth je gegevens naar je M-VAVE
FM-1. **Je stappen bepalen het tempo. Je hartslag bepaalt hoeveel lagen er spelen.** Loop je sneller, dan versnelt de
beat. Stijgt je hartslag, dan komen er drums, bas en melodie bij.

![Tijdens het lopen](img/screen-lopen.png)

Zonder sensor werkt het ook: druk **REC** voor een demo met een nagebootste loper, of stel tempo en lagen zelf in.

## Verbinden met een Garmin

BEATit is gemaakt met de Forerunner 265 in gedachten. Het werkt met horloges die de activiteit *Virtual Run* hebben.

1. Kies op het horloge de activiteit **Virtual Run**. Staat ze niet in de lijst, voeg ze dan eerst toe.
2. Druk op de FM-1 **GLO**. Na enkele seconden staat je horloge in de lijst.
3. Kies het met **SELECT** en druk **SEL**.
4. Start de activiteit op het horloge. Bij de eerste hartslag begint de muziek vanzelf.

![De sensors in de buurt](img/screen-verbinden.png)

**Deel hartslag** kan ook. Dat stuurt enkel je hartslag, geen stappen, dus dan volgt het tempo je hartslag. Op de
Forerunner 265 zou dat via Bluetooth gaan. Oudere Garmins gebruiken er enkel ANT+ voor, en dat kan de FM-1 niet ontvangen.

Is het horloge al met een app zoals Zwift verbonden, sluit die app dan eerst.

## Verbinden met een hartslagband

Een Coospo of een andere band met standaard Bluetooth-hartslag werkt op dezelfde manier: doe hem om, druk **GLO**, kies
hem en druk **SEL**. Een band stuurt geen stappen. Het tempo volgt dan je hartslag zelf: 96 slagen per minuut wordt 96 bpm.

BEATit onthoudt je laatste sensor en verbindt er de volgende keer vanzelf mee. Er kan een sensor tegelijk verbonden zijn.

## Wat je ziet

- **Het hart** klopt op je hartslag, in de kleur van je inspanning: blauw is rustig, rood is voluit.
- **Tempo**, met eronder wat het bepaalt: je stappen, je hartslag, of je hand.
- **De zes lagen**. Een gekleurd blok speelt. Een gekleurd streepje betekent: die laag komt er in de volgende maten bij.
- **De grafiek** toont je hartslag van de laatste tien minuten.

| Laag | Vanaf (deel van je maximale hartslag) |
| --- | --- |
| PAD, met een zachte hartslag | altijd |
| KICK en bas | 50 % |
| HATS | 60 % |
| SNARE en de volle baslijn | 70 % |
| ARP | 80 % |
| LEAD | 90 % |

Stel daarom eerst met **K3** je maximale hartslag in. Hij staat op 185.

Sta je stil, dan valt de beat na drie seconden weg en blijft de pad over. Loop je verder, dan komt alles terug. Valt de
verbinding weg, dan speelt de muziek door in het laatste tempo tot de sensor terug is.

## Knoppen

| Knop | Wat |
| --- | --- |
| PLAY | Muziek starten en stoppen |
| GLO | Sensor verbinden |
| SEL | Op die pagina: de gekozen sensor verbinden of loslaten |
| REC | Demo: een nagebootste loper van 100 seconden |
| SEQ | Wisselen tussen *volgt jou* en *met de hand* |
| SELECT, ALGO | Stijl: LOOPBEAT, DRUM+BASS, SYNTHWAVE, DISCO |
| PRESET | Toonsoort |
| K1 | Tempo, met de hand (50 tot 200) |
| K2 | Lagen. Volgt hij je hartslag, dan is het een extra: 3 minder tot 3 meer |
| K3 | Je maximale hartslag |
| K4 | Volume van de toetsen. Op de verbindpagina: hoe de stappen geteld worden |
| Toetsen | Meespelen: elke toets past in de toonsoort. Wit is melodie, zwart is bas |
| OCT- / OCT+ | Octaaf van de toetsen |
| SAVE | Instellingen bewaren |
| FX | Overzicht van de knoppen |
| MASTER | Volume |

## Als het niet klopt

| Probleem | Wat te doen |
| --- | --- |
| Je horloge staat niet in de lijst | Staat Virtual Run of Deel hartslag aan? Is er geen andere app mee verbonden? |
| Het tempo is de helft of het dubbele van je stappen | Sommige sensors tellen maar een voet. BEATit merkt dat meestal zelf. Zo niet, zet *STAPPEN* met K4 op de verbindpagina op DUBBEL of ZOALS VERZONDEN |
| Er komen te weinig lagen bij | Zet K3 (maximale hartslag) lager, of K2 hoger |
| "geen hartslag gevonden" | Dit toestel stuurt geen standaard hartslag of stappen |

## Goed om te weten

- De muziek volgt het *aantal* stappen per minuut, niet elke stap apart. De kick valt dus niet precies samen met je voet.
- Een sensor stuurt ongeveer een keer per seconde een gemiddelde. BEATit laat het tempo daarnaartoe glijden.
- BEATit is geen medisch toestel. Luister bij het sporten naar je lichaam, en in het verkeer naar het verkeer.
