# Copycat: manual

Play a song from your phone through the M-VAVE FM-1 and press REC when you hear a lead sound you like. Copycat finds the
note, builds a synth sound like it, and puts it on the keys.

![Listening, copying, the copy, and its knobs](img/overview.png)

## Copy a sound

1. Connect the phone to the FM-1's USB-C port. The FM-1 is a USB sound card: an Android phone usually sends its sound
   there by itself. If it does not, choose the USB device as the output in the phone's media controls.
2. Play the song and turn the phone's volume up. MASTER sets how loud the FM-1 is.
3. Press **REC** just after you heard the sound. Copycat looks back four seconds, so you need not be quick.
4. Wait a few seconds while it copies. You can play the keys meanwhile, with the sound you had.
5. Press **PLAY** to hear the original note and then the copy.

Then play. The music goes on, so you can play along. TUNE is set to the song's own tuning.

No phone at hand? Press PLAY for the demo, and REC after a few seconds.

**Did it take the wrong note?** The bar at the bottom shows the notes it found. Turn SELECT to copy another one. If the
note is right but an octave off, press GLO and turn K4.

## What you see

- **MATCH** says how alike the copy is to the note it measured, from 0 to 100. Your ears have the last word.
- **ALONE** says how much of what sounded was the lead itself. Under 40 % other instruments leak into the copy, and MATCH
  says less. Look for a spot where the lead plays more by itself.
- **The bars** are the harmonics of the sound: orange the original, green the copy.
- **The clip** is what it caught, with the notes in it. The orange one was copied.

## How it copies

Copycat measures each harmonic of the note at up to eight moments, from the attack to the end, and takes off what sounds
between the harmonics, since that is not the lead's. It also measures vibrato, how the note fades and how it stops. Then it
plays its copy to itself, listens with the same ear, compares the two and adjusts: the harmonics, how far detuned voices
are apart, some breath. What brings the copy nearer stays.

## Which sounds work

- **Good:** synth leads, square and saw waves, detuned saws, FM sounds, organs, flutes. One note at a time.
- **Harder:** a lead deep in a full mix. Copycat may take a note of the chords or the bass; choose another with SELECT, or
  another spot in the song.
- **A flavour at best:** voices with words, distorted guitars, chords, drums. Echo and reverb are not copied as such; they
  blur what is measured.
- Everything above 10 kHz is left out. K1 (BRIGHT) can bring some air back.

It was tried on six made-up sounds, alone, with reverb, and in a mix with drums, bass and chords. Alone, each copy was
nearer to its original than to any of the other five. With the lead as loud as all the rest together, it took a note of
the chords in half of the cases. Real recordings are harder than that.

## Shape it

The four knobs do this on the home screen and the SOUND page. ENV, LFO and GLO open the pages.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| SOUND (ENV) | BRIGHT | ATTACK: a slower start | RELEASE | WIDE: detuned voices |
| MOVEMENT (LFO) | VIBRATO | SPEED | BREATH | FADE: how fast a held note dies |
| SETUP (GLO) | MUSIC: its level | KEYS: their level | TUNE | HEARD AT: the note an octave up or down, copied again |

Press a key harder while you hold it for vibrato.

## Keep it

SAVE shows the twelve places. SELECT chooses one, SAVE again keeps the sound there, HOME goes back. PRESET walks through
the sounds you kept.

## The controls

| Control | What |
| --- | --- |
| REC | Copy what you just heard; again: listen for a new sound |
| PLAY | The original, then the copy; with no music and no copy: the demo |
| SELECT | Copy another note of the clip |
| PRESET | The sounds you kept |
| ALGO | The keys: POLY, MONO, or GLIDE (hold a key and press the next: the note slides) |
| OCT- / OCT+ | The octave of the keys |
| SAVE | Keep the sound (lit when it is not kept yet) |
| ENV, LFO, GLO | The pages SOUND, MOVEMENT, SETUP |
| FX | Help on the screen, two pages |
| HOME | The home screen |
| MASTER | Volume |

A MIDI keyboard on the TRS input plays too, with pitch bend and the modulation wheel.
