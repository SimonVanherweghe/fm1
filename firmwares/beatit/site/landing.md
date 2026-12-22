# BEATIT

BEATit maakt op de M-VAVE FM-1 muziek op je lichaam. Een Garmin-horloge in Virtual Run of een hartslagband verbindt via
Bluetooth: je stappen bepalen het tempo, en je hartslag hoeveel lagen er spelen.

![Tijdens het lopen](manual/img/screen-lopen.png "BEATIT")

Dit is versie {{VERSION}}. Installeren is op eigen risico; de installer kan de firmware van M-VAVE terugzetten.

- [Probeer het in de browser](emu/), met geluid. Druk REC voor de demo: een nagebootste loper.
- [Installeer](install/) het vanuit Chrome of Edge, met de FM-1 via USB verbonden.
- De [Handleiding](manual/) legt het verbinden en de knoppen uit.
- [Download {{PKG}}](firmware/{{PKG}}) voor de installer op de commandoregel: `python3 base/tools/fm1_install.py {{PKG}}`.
- [Alle versies](../), en [alle firmwares](../../).
- Gebouwd op fm1-base, felucca-bsp (Felucca, Leo Kuroshita, Hügelton Instruments) en de Bluetooth-stack van Optimist
  (Henri David). MPL-2.0.

M-VAVE, FM-1, Garmin en Coospo zijn handelsmerken van hun eigenaars. BEATIT is aan geen van hen verbonden.
