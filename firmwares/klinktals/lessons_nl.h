/* SPDX-License-Identifier: MPL-2.0 */
/* KLINKTALS: the course's texts in Dutch, for the option Language. The same order as lessons.h: a lesson, a page or a
 * unit added there gets its line here (the build stops when the numbers differ).
 * Part of the unity build: included from app.c, after lessons.h. */
#pragma once

typedef struct {
    const char *head, *body;                 /* a lesson: its name and goal; a theory page: its title and text */
} text_nl_t;

static const text_nl_t LESSONS_NL[] = {
    {"Do en sol", "Je hoort de toonsoort,\ndan 1 toon: do of sol.\nSpeel hem na."},   /* 1.1 */
    {"Do mi sol", "Het majeurakkoord:\ndo, mi en sol (1 3 5)."},   /* 1.2 */
    {"Erbij: la", "La (6) komt erbij.\nsol-mi-la: het oudste\nmotiefje ter wereld."},   /* 1.3 */
    {"Pentatonisch", "Re (2) erbij: de pentatonische\ntoonladder 1 2 3 5 6.\nDe basis van pop."},   /* 1.4 */
    {"Lage sol en la", "Nu ook onder do:\nlage sol (5) en la (6)."},   /* 1.5 */
    {"Fa en si", "De volledige majeurladder:\nfa (4) en si (7) erbij.\nDe halve tonen!"},   /* 1.6 */
    {"Elke toonsoort", "Elke vraag een nieuwe\ntoonsoort. Do verschuift,\nde rollen blijven."},   /* 1.7 */
    {"Do re mi", "Twee tonen na elkaar,\nmet stapjes: do re mi."},   /* 2.1 */
    {"2 tonen penta", "Twee tonen uit de\npentatonische ladder."},   /* 2.2 */
    {"3 tonen stappen", "Drie tonen die stapsgewijs\nbewegen in majeur."},   /* 2.3 */
    {"3 tonen penta", "Drie tonen pentatonisch,\nook met sprongen."},   /* 2.4 */
    {"4 tonen penta", "Vier tonen. Zing ze eerst\nin je hoofd terug."},   /* 2.5 */
    {"4 tonen majeur", "Vier tonen in majeur,\nin wisselende toonsoorten."},   /* 2.6 */
    {"Hooks rond do", "Korte hooks met ritme.\nDe tonen tellen, het\nritme speel je gewoon mee."},   /* 3.1 */
    {"Hooks met sprongen", "Hooks die springen,\nook onder do."},   /* 3.2 */
    {"Mineur hooks", "Mineur: dezelfde ladder,\nmaar thuis is nu la.\nDonkerder, typisch pop."},   /* 3.3 */
    {"Lange hooks", "Langere hooks in\nwisselende toonsoorten."},   /* 3.4 */
    {"Bas: I en V", "Je hoort 4 akkoorden.\nSpeel de bas: de grondtoon\nvan elk akkoord (I of V)."},   /* 4.1 */
    {"Bas: I IV V", "De drie hoofdakkoorden\nvan pop, rock en blues."},   /* 4.2 */
    {"De popvier", "I V vi IV en zijn\nfamilie: duizenden songs."},   /* 4.3 */
    {"Alle akkoorden", "Ook ii, iii en vi:\nalle akkoorden van\nde toonsoort."},   /* 4.4 */
    {"Popvier, elke key", "De popvier in\nwisselende toonsoorten."},   /* 4.5 */
    {"I IV V spelen", "Speel het akkoord na,\nin elke ligging. Laat los\nom te controleren."},   /* 5.1 */
    {"ii iii vi spelen", "De mineurakkoorden\nvan de toonsoort."},   /* 5.2 */
    {"Alle drieklanken", "Majeur en mineur door\nelkaar, in de toonsoort."},   /* 5.3 */
    {"Op elke toon", "Majeur of mineur op\neen willekeurige toon."},   /* 5.4 */
    {"Mineur penta", "1 b3 4 5 b7 boven een\nbluesgroove. Hoor de\nspanning van b3 en b7."},   /* 6.1 */
    {"Blue note b5", "De bluestoonladder:\nb5 erbij."},   /* 6.2 */
    {"Blues licks", "Klassieke bluesfrasen.\nSpeel ze na."},   /* 6.3 */
    {"Bluesbas", "Grondtonen van de\n12-maten blues:\nI7 IV7 V7."},   /* 6.4 */
    {"7-akkoorden", "Het dominant septiem-\nakkoord: 1 3 5 b7.\nSpeel het na."},   /* 6.5 */
    {"Akkoordtonen", "1 3 5 7 van maj7,\nboven een ii-V-I."},   /* 7.1 */
    {"Chromatisch", "Alle 12 tonen.\nOok de 'verkeerde'\nklinken in jazz."},   /* 7.2 */
    {"ii-V-I bas", "Grondtonen van jazz-\nreeksen, elke vraag\neen andere toonsoort."},   /* 7.3 */
    {"Gidstonen", "Terts en septiem van\nDm7 G7 Cmaj7: de lijn\ndie de akkoorden draagt."},   /* 7.4 */
    {"7-akkoorden", "maj7, m7 en 7.\nSpeel ze na."},   /* 7.5 */
    {"Bebop", "Omspelingen en loopjes\nuit de bebop."},   /* 7.6 */
    {"Vrij spelen", "Speel wat je wil. Het\nscherm toont noot,\ninterval en akkoord."},   /* 8.1 */
};

static const text_nl_t PG_NL1[] = {
    {"Relatief gehoor", "Je leert niet elke toon\nonthouden, maar zijn ROL:\nhoe hij klinkt tegenover\n'thuis' (do). Zo herken\nje melodieen in elke\ntoonsoort. Zo leren ook\nde meeste pop- en\njazzmuzikanten."},
    {"Het klavier", "Witte toetsen:\nC D E F G A B, steeds\nopnieuw. C ligt net links\nvan de groep van twee\nzwarte toetsen.\nPLAY: de C's op de FM-1."},
    {"Do re mi = 1 2 3", "do re mi fa sol la si do\ndo = 1   re = 2   mi = 3\nfa = 4   sol = 5   la = 6\nsi = 7   en weer do.\nIn C majeur: de witte\ntoetsen C D E F G A B C."},
    {"Halve en hele tonen", "Een halve toon is de\nvolgende toets, wit of\nzwart. Majeur: heel heel\nHALF heel heel heel HALF.\nDe halve tonen zitten\ntussen mi-fa en si-do."},
    {"Pentatonisch", "Laat fa en si weg:\n1 2 3 5 6 (do re mi sol\nla). Geen halve tonen,\ndus klinkt alles samen.\nDe meeste pophooks en\nfolkliedjes passen erin."},
    {"Sol-mi-la", "Kinderen over de hele\nwereld zingen eerst\nsol-mi en sol-mi-la.\nDaarom begint de cursus\nmet do, sol, mi en la."},
    {"Zo oefen je", "1. Luister naar de\n   toonsoort (cadens).\n2. Zing de toon in je\n   hoofd, voel naar waar\n   hij 'thuis' wil.\n3. Zoek hem op de toetsen.\nNa een juist antwoord hoor\nje hem naar do lopen."},
};
static const text_nl_t PG_NL2[] = {
    {"Melodie", "Een melodie is een rij\ntonen met een richting:\nomhoog, omlaag of gelijk.\nStap = naastliggende toon\nin de ladder. Sprong =\ngroter. Let eerst op de\nrichting, dan op de rol."},
    {"Onthouden", "Zing het motief na in je\nhoofd voor je speelt.\nBegin bij de eerste toon:\nwelke rol heeft die?\nDe rest volgt per stap.\nPLAY speelt opnieuw,\nzo vaak je wil."},
};
static const text_nl_t PG_NL3[] = {
    {"Hooks", "Een hook is een kort\nmelodietje dat blijft\nhangen. Vaak pentatonisch,\nmet herhaling. Leer\nliedjes die je kent op\ndezelfde manier: kort\nstuk, luisteren, naspelen."},
    {"Mineur", "Zelfde witte toetsen,\nmaar 'thuis' is A (la):\nA B C D E F G = A mineur.\nIn de lessen noemen we\nmineur-thuis gewoon 1.\nMineur: kleine terts b3."},
    {"Ritme", "Het toestel controleert\nde tonen, niet het ritme.\nMaar speel toch mee in\nhet ritme: zo leer je de\nhele frase, zoals je ze\nzingt."},
};
static const text_nl_t PG_NL4[] = {
    {"Akkoorden", "Een akkoord = tonen om de\nandere uit de ladder\nopgestapeld (tertsen).\nOp do: C E G = C majeur."},
    {"Akkoorden in C", "Elke toon heeft zijn\nakkoord: I ii iii IV V vi\nC  Dm Em  F  G  Am\nHoofdletter = majeur,\nklein = mineur.\nPLAY: C Dm Em F."},
    {"De popvier", "I V vi IV: in C is dat\nC G Am F. Draai de volg-\norde en je hebt honderden\nhits. Leer de bas te horen\nen je kan de akkoorden\nvan bijna elk popnummer\nvinden."},
    {"De bas", "De bas speelt meestal\nde grondtoon: de naam\nvan het akkoord.\nLuister naar de laagste\ntoon en zoek hem."},
};
static const text_nl_t PG_NL5[] = {
    {"Majeur akkoord", "Grondtoon + 4 halve tonen\n(grote terts) + 3 halve\ntonen (kleine terts).\nC E G. Klinkt open,\nvrolijk."},
    {"Mineur akkoord", "Grondtoon + 3 + 4.\nA C E = Am.\nKlinkt donkerder.\nHet verschil zit enkel\nin de middelste toon."},
    {"Omkeringen", "Dezelfde tonen in een\nandere volgorde: E G C\nis ook C. Elke ligging\ntelt, ook gebroken\nspelen. Laat alle toetsen\nlos om te controleren."},
};
static const text_nl_t PG_NL6[] = {
    {"De blues", "12 maten:\nI  I  I  I\nIV IV I  I\nV  IV I  V\nIn C: C7 F7 G7.\nBasis van rock, soul,\nfunk en jazz."},
    {"Mineur pentatonisch", "1 b3 4 5 b7\nIn C: C Eb F G Bb.\nDe toonladder van bijna\nelke gitaarsolo, ook\nboven een majeurakkoord."},
    {"Blue note", "Voeg b5 toe (Gb in C):\nde bluestoonladder.\nb3 en b5 schuiven graag\nnaar 3 en 5."},
    {"Septiemakkoord", "Majeur + kleine septiem:\nC E G Bb = C7.\nIn de blues is elk\nakkoord een 7-akkoord."},
};
static const text_nl_t PG_NL7[] = {
    {"Septiemen", "Jazz stapelt verder:\nCmaj7 = C E G B\nDm7   = D F A C\nG7    = G B D F\nPLAY: Cmaj7."},
    {"ii - V - I", "Dm7 G7 Cmaj7: de\nbasisbeweging van jazz.\nDe bas springt telkens\neen kwart omhoog\n(of kwint omlaag)."},
    {"Gidstonen", "De terts en septiem\nbepalen het akkoord.\nDm7 G7 Cmaj7:\nF+C, F+B, E+B. Ze bewegen\nmet halve tonen: zo\nklinkt jazz soepel."},
    {"Naderingstonen", "Een akkoordtoon kan je\n'omspelen': van boven en\nvan onder, chromatisch.\nD B C omcirkelt C.\nTypisch bebop."},
    {"Akkoorden zoeken", "Tip: in VRIJ spelen toont\nhet scherm welk akkoord\nje vasthoudt. Handig om\neen liedje uit te\nzoeken."},
};
static const text_nl_t PG_NL8[] = {
    {"Vrij spelen", "Het scherm toont de\nnoot, het interval\ntussen 2 tonen en de\nnaam van het akkoord.\nOCT- en OCT+ schuiven.\nZoek liedjes uit die je\nkent: eerst de melodie,\ndan de bas."},
};

static const char *const UNITS_NL[] = {"THUIS", "MOTIEFJES", "POP HOOKS", "BAS", "AKKOORDEN", "BLUES", "JAZZ", "VRIJ"};
static const text_nl_t *const PAGES_NL[] = {PG_NL1, PG_NL2, PG_NL3, PG_NL4, PG_NL5, PG_NL6, PG_NL7, PG_NL8};

_Static_assert(N(LESSONS_NL) == N(LESSONS) && N(UNITS_NL) == N(UNITS) && N(PAGES_NL) == N(UNITS), "a text without its Dutch");
_Static_assert(N(PG_NL1) == N(PG_U1)
               && N(PG_NL2) == N(PG_U2)
               && N(PG_NL3) == N(PG_U3)
               && N(PG_NL4) == N(PG_U4)
               && N(PG_NL5) == N(PG_U5)
               && N(PG_NL6) == N(PG_U6)
               && N(PG_NL7) == N(PG_U7)
               && N(PG_NL8) == N(PG_U8), "a page without its Dutch");
