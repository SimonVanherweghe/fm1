# PARTITUUR: manual

PARTITUUR writes the sheet music of what you play on your M-VAVE FM-1, on an HP 7475A pen plotter. You play to a metronome.
Each time a beat is over, its notes go to the plotter, which draws them while you play on.

![Eight bars, as the plotter draws them](img/voorbeeld.png)

The plotter is slower than you are: it runs behind, and goes on drawing for a while after you stop. Nothing is lost.

## What you need

- An HP 7475A with a serial port (RS-232, option 001), paper (A4 or A3) and a pen in slot 1.
- A USB-to-RS232 adapter (FTDI, Prolific PL2303, CH340, CP210x or CDC).
- A cable from the adapter (9 pins) to the plotter (25 pins). See *The cable*.
- **One of these two**: a computer with Chrome or Edge, or a USB-C hub with its own power supply.

Plugging the adapter straight into the FM-1 does not work: the FM-1's USB port does not give 5 volts.

## The cable

An ordinary extension cable or a 9-to-25-pin adapter is usually wired differently. HP's own cable is the **HP 24542G**. You
can also make one yourself:

| Adapter (DB9) | Plotter (DB25) | Signal |
| --- | --- | --- |
| 2 | 2 | plotter to FM-1 |
| 3 | 3 | FM-1 to plotter |
| 5 | 7 | ground |
| 8 (and 6) | 20 | plotter ready |
| 4 | 5 and 6 | FM-1 ready |
| 1 | 4 | |
| 7 | 8 | |

The first three wires are required. PARTITUUR itself asks the plotter how much room is left in its memory.

## The switches on the back of the plotter

| Switch | Position | Meaning |
| --- | --- | --- |
| S1 | 0 | no parity |
| S2 | does not matter | |
| Y/D | D | directly connected |
| US/MET | MET | metric paper |
| A3/A4 | A4 | (or A3, as in the options) |
| B4 B3 B2 B1 | 1 0 1 0 | 9600 baud |

Then switch the plotter off and on again. On the front, ENTER and SIZE change between A4 and A3.

## Connecting through a computer

This is how PARTITUUR is set up.

1. Connect the FM-1 to the computer, and the adapter with the plotter too.
2. Open the page [Connect the plotter](../plotter/) in Chrome or Edge.
3. Click *Connect the FM-1* and allow MIDI. Click *Choose the port* and pick the adapter.
4. The FM-1 now says "plotter ready". Leave the page open.

## Connecting without a computer

1. In the options (GLO), choose *Plotter via: USB adapter*.
2. Plug the powered hub into the FM-1, and the adapter into the hub.
3. After a few seconds it says "plotter ready".

The FM-1 always starts as a USB device and switches over after 4 seconds without a computer. So on a computer it simply
keeps working, also to install an update.

This direct connection has only been tested in a simulation. If it does not work, use the computer.

## A test sheet first

Load paper and press **FX**. The plotter draws four bars with every kind of note. That shows you at once whether the cable,
the switches and the pen are right.

## Playing

1. Choose the tempo, the time, the key and the staff.
2. Press **PLAY**. You hear a bar of count-in, then the recording starts.
3. Play to the metronome. You see the score grow on the screen.
4. Press **PLAY** to stop. After 8 silent bars the recording stops by itself.

When the sheet is full, the plotter puts the pen away. The screen asks "new sheet: SAVE". You can play on in the meantime.
Load a new sheet and press **SAVE**. A new piece also starts on a new sheet.

| Button | What it does |
| --- | --- |
| Keys | Play. A MIDI keyboard on the TRS input works too |
| PLAY | Starts and stops the recording |
| FX | The test sheet |
| REC | Draws the last piece once more |
| SAVE | There is a new sheet in the plotter |
| HOME | Stops plotting (the plotter still draws what it already holds) |
| GLO | Options |
| OCT- / OCT+ | Octave |
| K1, SELECT, ALGO | Tempo |
| K2, PRESET | Time |
| K3 | Key |
| K4 | Staff |
| MASTER | Volume |

## Options (GLO)

SELECT picks a row, ALGO changes the value, HOME saves.

![The options](img/screen-opties.png)

| Option | Values |
| --- | --- |
| Tempo | 40 to 200 |
| Time | 2/4, 3/4, 4/4 |
| Key | from 5 flats to 5 sharps, major / minor |
| Staff | treble, bass, piano (two staves, split at middle C) |
| Finest note | 8ths, 8ths + triplets, 16ths, 16ths + triplets |
| Metronome | on, or count-in only |
| Paper | A4, A3 (as on the plotter) |
| Plotter via | computer, USB adapter |
| Pens | 1 for all, or 1 for the staves and 2 for the notes |
| Speed | fast, half, slow (for pens that skip) |

Do not choose a finer note than you need: the coarser, the neater the score when you do not play exactly on the beat.

## What it does not do

- It does not follow your tempo: you play to the metronome.
- Each staff has one voice. A long note under a moving melody on the same staff is written shorter.
- No fingering, dynamics, slurs, text or repeat signs.

## If it does not work

| On the screen | What to do |
| --- | --- |
| no computer | Open the page *Connect the plotter* and open both connections |
| no adapter | Does the hub have its own power supply? Is the adapter in the hub? |
| unknown adapter | PARTITUUR does not know this type. Use the computer |
| plotter silent | The plotter does not answer: is it on, is the cable right (wires 2 and 3), are the switches at 9600 baud? |
| the plotter draws nonsense, or ERROR is lit | The switches for baud and parity |
| the drawing runs off the sheet | Set A4 or A3 the same on the plotter and in the options |

To test the plotter without the FM-1: hold P1 and P2 while you switch it on, and it draws its own test plot. Do not leave
pens in the plotter: they dry out.
