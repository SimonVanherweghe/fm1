# TeslaTunes: manual

TeslaTunes turns a drive into music. Your M-VAVE FM-1 connects to your Tesla over Bluetooth. **Speed sets the tempo and how
many layers play. Power opens up the sound. Braking drops the beat, and it comes back when you accelerate.** Parked, it
works the other way round: the keys flash the car's lights and sound its horn.

![On the motorway](img/screen-drive.png)

No car at hand? Press **REC** for a demo ride: a town, a traffic light, a motorway, and home.

> **This is a first version.** It was tested in a simulator and against Tesla's published code, not yet in a real car. Set
> it up while parked. While you drive, leave the FM-1 to a passenger.

## Connecting your car

You need the car's VIN and one of your Tesla key cards. Sit in the car, parked.

1. Press **GLO**, then **EDIT**, and enter the **VIN**. You find it in the Tesla app, or on the car's screen under
   Controls > Software. **SELECT** changes a character, **SEL** goes to the next one, and the white keys type 0 to 9. The
   first four characters are a guess, so correct them if yours differ.
2. Press **SEL** on the last character. The FM-1 looks for the car.
3. When it asks *May I have a key?*, choose what the FM-1 may do with **SELECT** and press **SEL**.
4. Tap your key card on the console, as you do to start the car, and confirm on the car's screen.

![Entering the VIN](img/screen-vin.png) ![Which key](img/screen-key.png)

| Choice | What it allows |
| --- | --- |
| LISTEN + PLAY | Music from the ride, plus the lights and the horn. The car sees this as a **driver key** |
| LISTEN ONLY | Music from the ride. No lights, no horn |

You do this once. After that the FM-1 connects by itself when it is near the car.

### About that key

- A driver key is a real key to your car. TeslaTunes only contains the commands for reading the drive data, flashing the
  lights and sounding the horn. It cannot unlock or start the car. But treat an FM-1 with a driver key as you treat a key card.
- The key is made on your FM-1, stays there, and is not shown or sent anywhere. The FM-1 talks straight to the car, without
  internet or a Tesla account.
- To take the key away, remove it on the car's screen under **Controls > Locks**. Do that before you sell or lend out
  the FM-1.

## On the road

The music starts by itself when you shift out of P.

| The car | The music |
| --- | --- |
| Speed | Tempo, and the layers: bass from walking pace, kick from 22 km/h, snare from 42, arpeggio from 63, melody from 86 |
| Power | Opens the filters, and the motor's voice gets louder |
| Braking | The drop: drums and bass fall away until you accelerate again |
| Standing still | A pad with a soft pulse |
| R | The arpeggio runs backwards, with a beep |
| P | The last chord fades, and the music stops |

Above 110 km/h nothing more is added, so there is nothing to gain by going faster.

The **motor's voice** is a synthesizer that follows your speed along the notes of the key. Set its volume with **K3**.

Every 16 bars the FM-1 picks other chords, another bass line, arpeggio and melody. A passenger can play along: every key
fits. White keys are melody, black keys are bass.

![Braking](img/screen-drop.png)

The bar under the road shows the power: orange to the right is used, green to the left is given back to the battery.

## Parked: playing the car

![Parked](img/screen-parked.png)

- **ENV** sets the lights: on the keys, on the beat, or off. *On the beat* works while music plays: press **PLAY**, and
  set the speed for the music with **K1**.
- **SEQ** arms the horn. The last key on the right then sounds it. It switches itself off when you drive away.

The car accepts these only in P. Lights flash at most every 0.7 seconds and the horn every 2 seconds. Lights that arrive
before or after the beat can be shifted: press **GLO** and turn **K4**. Mind your neighbours: in many places the horn is
only allowed as a warning.

Tesla has no command for the wipers, headlights or indicators, so the FM-1 cannot play those.

After five minutes without music or a key press the FM-1 lets go of the car so that it can sleep. Any key connects again.

## Buttons

| Button | What it does |
| --- | --- |
| PLAY | Starts and stops the music |
| REC | Demo: a ride of almost two minutes |
| GLO | Your car: connect, let go, how fast it answers |
| EDIT | Enter the VIN |
| SEL | On the car page: connect, ask for a key, or let go |
| ENV | Lights: on the keys, on the beat, off |
| SEQ | Arms the horn |
| SELECT, ALGO | Style: NIGHT DRIVE, AUTOBAHN, ELECTRIC, COAST |
| PRESET | Key of the music |
| K1 | Speed for the music when parked or without a car |
| K2 | More or fewer layers |
| K3 | The motor's voice |
| K4 | Volume of the keys. On the car page: how early the lights go |
| OCT- / OCT+ | Octave of the keys |
| SAVE | Saves the settings. The car is saved by itself when the music stops |
| HOME, FX | Main screen, overview of the buttons |

## Sound in the car

The FM-1 plays through its own speaker or its headphone jack, for example to a portable speaker. The car does not play it
by itself.

## If something is wrong

| Problem | What to do |
| --- | --- |
| It keeps looking for the car | Check the VIN. Stand next to the car and open a door to wake it. A Tesla talks to only a few Bluetooth devices at once, so switch off Bluetooth on one of the phones |
| "another Tesla is here" | It sees a Tesla, but not the one with this VIN |
| It asks for a key again | The card was not tapped in time or the key was removed. Press SEL and tap again |
| "THIS KEY MAY ONLY LISTEN" | You chose LISTEN ONLY. Remove the key in Controls > Locks, then ask for the other one |
| "The car is silent" | The car's computer is asleep. Open a door, or press the brake |
| "signal lost" on the road | The music plays on at the same speed, for up to a minute, until the car answers again |

## Good to know

- The FM-1 asks the car for its speed about five times a second. The tempo follows over a few seconds, on purpose.
- TeslaTunes was made with a Model Y in mind. Other Teslas that support a phone as key use the same protocol, but are untested.
- Not affiliated with Tesla.
