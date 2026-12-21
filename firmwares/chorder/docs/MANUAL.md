# CHorder: manual

Connect your phone to the M-VAVE FM-1 with a USB-C cable and play some music. CHorder plays it through the FM-1 and
shows its chords. The next chord is on the screen before you hear it, so you have time to move your hands.

![The live screen, the chord sheet, the ear and the help page](img/overview.png)

## Start

1. Connect the phone to the FM-1's USB-C port. The FM-1 is a USB sound card: an Android phone usually sends its sound
   there by itself. If it does not, choose the USB device as the output in the phone's media controls.
2. Play a song (Spotify, YouTube, a file) and turn the phone's volume up. MASTER sets how loud the FM-1 is.
3. After a second or two the first chord appears. The key follows once the song has shown enough of its notes.

No phone at hand? Press PLAY for the demo.

## The live screen

- **The big name** is the chord you hear now. Its place in the key is in the corner: I, IV, V, vi and so on.
- **NEXT** is the chord that comes, with a bar that runs out as it gets closer.
- **The keyboard** shows the chord's notes on the FM-1's own keys. The real keys light up the same way, the root a
  little brighter.
- **The timeline** shows the last seconds and what is coming. The white line is now.

Chords that belong together have colours that are close: the colours follow the circle of fifths.

With no music, hold a chord on the keys and CHorder names it.

## Looking ahead

The music waits about a second and a half inside the FM-1 while CHorder listens to it. That is how it knows the next chord
early. So pause and play on the phone take that long to be heard too. K1 changes it:

| K1 | What you get |
| --- | --- |
| ON | The next chord up to 0.9 seconds early |
| IN SYNC | A wait of 0.7 seconds: the chord changes on the screen as you hear it |
| OFF | No wait, for video: the chords come about 0.6 seconds late |

## Playing along

- **PIANO** (the default): the keys are a normal keyboard. Follow the lights.
- **MAGIC** (SEQ): every key fits. The white keys are the notes of the chord and one that colours it, from low to high;
  the black keys are the chord's own notes, lower. Keep keys down and they change with the song.
- **BAND** (ARP): the FM-1 plays the chords and the root in the bass itself. Turn the music down with K2 and you hear
  only its version. It plays chords, not the song's melody.

A MIDI keyboard on the TRS input plays too.

## The chord sheet

EDIT shows every chord heard, four on a line. The line under each one shows how long it lasted.

- SELECT scrolls.
- PLAY, once the music has stopped, plays the sheet back in the song's own time.
- REC starts a new sheet. Do this before a song you want to keep.
- SAVE keeps the sheet and the settings, one sheet at a time.

The sheet holds 200 chords; after that the oldest go.

## The controls

| Control | What |
| --- | --- |
| HOME | The live screen |
| EDIT | The chord sheet |
| LFO | What the FM-1 hears: the strength of each note, the bass under it, the song's tuning |
| FX | Help on the screen (twice: the knobs) |
| PLAY | The demo; on the sheet, replay |
| SEQ or ALGO | Keys: PIANO or MAGIC |
| ARP | BAND on or off |
| REC | A new sheet |
| SAVE | Keep the sheet and the settings (lit when a setting changed) |
| OCT- / OCT+ | The octave of the keys |
| PRESET | The sound: e-piano, organ, pad, pluck |
| K1 | Look ahead: OFF, IN SYNC, ON |
| K2 | The level of the music |
| K3 | The level of the keys and the band |
| K4 | Left: major and minor chords only. Right: also 7, maj7, m7, sus4 and dim |
| MASTER | Volume |

## How good is it?

CHorder listens to the whole mix, and it guesses. On 40 made-up pop songs that it was not tuned on (drums, bass, a melody,
compressed as a streaming service does), it had the root and major or minor right about 90 % of the time, and the exact
chord with its seventh about 75 %. Those songs came from a synthesizer; real recordings are harder.

- It does best with clear guitar, piano or keys, and chords of a second or more.
- Fast changes, walking bass lines, heavy distortion and rap over drums make it miss.
- It knows seven kinds of chord. A 9 or a 6 shows as the nearest one, and an inversion as its plain chord.
- If it jumps between, say, C and Cmaj7, turn K4 left.
