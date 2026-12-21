# PARTITUUR: handleiding

PARTITUUR schrijft de partituur van wat je op je M-VAVE FM-1 speelt, op een HP 7475A penplotter. Je speelt op een
metronoom. Telkens als een tel af is, gaan de noten ervan naar de plotter, die ze tekent terwijl jij verder speelt.

![Acht maten, zoals de plotter ze tekent](img/voorbeeld.png)

De plotter is trager dan jij: hij loopt achter en tekent na het stoppen nog even door. Niets gaat verloren.

## Wat je nodig hebt

- Een HP 7475A met seriële poort (RS-232, optie 001), papier (A4 of A3) en een pen in vakje 1.
- Een USB-naar-RS232-adapter (FTDI, Prolific PL2303, CH340, CP210x of CDC).
- Een kabel van de adapter (9 pinnen) naar de plotter (25 pinnen). Zie *De kabel*.
- **Een van deze twee**: een computer met Chrome of Edge, of een USB-C-hub met eigen voeding.

De adapter rechtstreeks in de FM-1 steken werkt niet: de USB-poort van de FM-1 geeft geen 5 volt.

## De kabel

Een gewone verlengkabel of een verloopstukje van 9 naar 25 pinnen is meestal anders bedraad. HP's eigen kabel is de
**HP 24542G**. Zelf maken kan ook:

| Adapter (DB9) | Plotter (DB25) | Signaal |
| --- | --- | --- |
| 2 | 2 | plotter naar FM-1 |
| 3 | 3 | FM-1 naar plotter |
| 5 | 7 | massa |
| 8 (en 6) | 20 | plotter klaar |
| 4 | 5 en 6 | FM-1 klaar |
| 1 | 4 | |
| 7 | 8 | |

De eerste drie draden zijn nodig. PARTITUUR vraagt de plotter zelf hoeveel plaats er nog in zijn geheugen is.

## De schakelaars achteraan op de plotter

| Schakelaar | Stand | Betekenis |
| --- | --- | --- |
| S1 | 0 | geen pariteit |
| S2 | maakt niet uit | |
| Y/D | D | rechtstreeks verbonden |
| US/MET | MET | metrisch papier |
| A3/A4 | A4 | (of A3, zoals in de opties) |
| B4 B3 B2 B1 | 1 0 1 0 | 9600 baud |

Zet de plotter daarna uit en weer aan. Vooraan wissel je met ENTER en SIZE tussen A4 en A3.

## Verbinden via een computer

Zo staat PARTITUUR ingesteld.

1. Verbind de FM-1 met de computer, en de adapter met de plotter ook.
2. Open de pagina [Plotter verbinden](../plotter/) in Chrome of Edge.
3. Klik *Verbind de FM-1* en sta MIDI toe. Klik *Kies de poort* en kies de adapter.
4. Op de FM-1 staat nu "plotter klaar". Laat de pagina open.

## Verbinden zonder computer

1. Kies in de opties (GLO) *Plotter via: USB-adapter*.
2. Steek de hub met eigen voeding in de FM-1, en de adapter in de hub.
3. Na enkele seconden staat er "plotter klaar".

De FM-1 start altijd als USB-apparaat en schakelt na 4 seconden zonder computer over. Aan een computer blijft hij dus
gewoon werken, ook om een update te installeren.

Deze rechtstreekse verbinding is alleen in een simulatie getest. Lukt ze niet, gebruik dan de computer.

## Eerst een testblad

Leg papier in, en druk **FX**. De plotter tekent vier maten met alle soorten noten. Zo zie je meteen of de kabel, de
schakelaars en de pen goed zijn.

## Spelen

1. Kies het tempo, de maat, de toonsoort en de balk.
2. Druk **PLAY**. Je hoort een maat aftellen, daarna begint de opname.
3. Speel op de metronoom. Op het scherm zie je de partituur groeien.
4. Druk **PLAY** om te stoppen. Na 8 stille maten stopt de opname vanzelf.

Is het blad vol, dan legt de plotter de pen weg. Het scherm vraagt "nieuw blad: SAVE". Je kan intussen verder
spelen. Leg een nieuw blad in en druk **SAVE**. Een nieuw stuk begint ook op een nieuw blad.

| Knop | Wat |
| --- | --- |
| Toetsen | Spelen. Een MIDI-keyboard op de TRS-ingang werkt ook |
| PLAY | Opname starten en stoppen |
| FX | Het testblad |
| REC | Het laatste stuk nog eens tekenen |
| SAVE | Er ligt een nieuw blad in |
| HOME | Stoppen met plotten (wat al in de plotter zit, tekent hij nog) |
| GLO | Opties |
| OCT- / OCT+ | Octaaf |
| K1, SELECT, ALGO | Tempo |
| K2, PRESET | Maat |
| K3 | Toonsoort |
| K4 | Balk |
| MASTER | Volume |

## Opties (GLO)

SELECT kiest een rij, ALGO verandert de waarde, HOME bewaart.

![De opties](img/screen-opties.png)

| Optie | Waarden |
| --- | --- |
| Tempo | 40 tot 200 |
| Maat | 2/4, 3/4, 4/4 |
| Toonsoort | van 5 mollen tot 5 kruisen, majeur / mineur |
| Balk | solsleutel, fasleutel, piano (twee balken, gesplitst op de centrale do) |
| Fijnste noot | achtsten, achtsten + triolen, zestienden, zestienden + triolen |
| Metronoom | aan, of enkel aftellen |
| Papier | A4, A3 (zoals op de plotter) |
| Plotter via | computer, USB-adapter |
| Pennen | 1 voor alles, of 1 voor de balken en 2 voor de noten |
| Snelheid | snel, half, traag (voor pennen die haperen) |

Kies de fijnste noot niet fijner dan nodig: hoe grover, hoe netter de partituur als je niet precies op de tel speelt.

## Wat het niet doet

- Het volgt je tempo niet: je speelt op de metronoom.
- Elke balk heeft één stem. Een lange noot onder een bewegende melodie op dezelfde balk wordt korter geschreven.
- Geen vingerzetting, dynamiek, bogen, tekst of herhalingstekens.

## Als het niet werkt

| Op het scherm | Wat te doen |
| --- | --- |
| geen computer | Open de pagina *Plotter verbinden* en open beide verbindingen |
| geen adapter | Heeft de hub eigen voeding? Zit de adapter in de hub? |
| onbekende adapter | Dit type kent PARTITUUR niet. Gebruik de computer |
| plotter zwijgt | De plotter antwoordt niet: staat hij aan, klopt de kabel (draden 2 en 3), staan de schakelaars op 9600 baud? |
| de plotter tekent onzin, of ERROR brandt | De schakelaars voor baud en pariteit |
| de tekening valt van het blad | A4 of A3 op de plotter en in de opties gelijk zetten |

De plotter zonder FM-1 testen: hou P1 en P2 ingedrukt terwijl je hem aanzet, en hij tekent zijn eigen testplaat.
Laat geen pennen in de plotter zitten: ze drogen uit.
