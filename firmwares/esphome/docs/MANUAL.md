# ESPHome: manual

With this firmware your M-VAVE FM-1 is an ESPHome device. Home Assistant finds it on your Wi-Fi by itself. **The keys,
buttons, knobs and chords become entities** you build automations on, and Home Assistant puts text on the screen, turns the
knobs and plays a tune.

![A text from Home Assistant](img/screen-tekst.png)

This is a **trial version**. It has been tested in a simulator, and with the software Home Assistant uses to talk to ESPHome.

## On your Wi-Fi

![The networks nearby](img/screen-netwerken.png)

1. Press **GLO**. After a few seconds the networks are in the list.
2. Pick yours with **SELECT** and press **SEL**.
3. Type the password on the keys. The screen shows which key is which character. **SEL** switches between small letters,
   capitals, digits and punctuation. **OCT-** erases the last character.
4. Press **PLAY**.

![Typing the password](img/screen-wachtwoord.png)

The FM-1 remembers the network and connects to it by itself the next time. It does not keep the password, only the key
calculated from it, and that stays on your FM-1. The network has to be 2.4 GHz, with WPA2.

## In Home Assistant

Once the FM-1 is on your Wi-Fi, it shows its address.

![Ready to be added](img/screen-verbonden.png)

1. In Home Assistant, go to **Settings > Devices & services**. The FM-1 is among the discovered devices.
2. Click **Add**. If it is not there, choose the **ESPHome** integration yourself and enter the address on the screen, with
   port 6053.
3. The top right of the FM-1 now says **Home Assistant**, and PLAY lights up.

| Entity | What it is |
| --- | --- |
| Key | An event for every key, with the note: `f3` to `g5` |
| Button | An event for every button: `play`, `rec`, `sel`, `arp`, `oct+` ... All buttons but GLO |
| Chord | The chord you are holding: `Cmaj7`, `Am`, `G7` ... Empty when you let go |
| Knob 1 to 4 | K1 to K4, from 0 to 100. They work both ways |
| Screen text | What is on the screen, up to 120 characters. Emptying it clears the screen |
| Doorbell, Done | Play a tune on the FM-1 |
| Symphony | Switch: the house symphony plays |

An example: play a C chord and the light comes on.

```yaml
triggers:
  - trigger: state
    entity_id: sensor.fm_1_chord       # look up the right name at the device
    to: "C"
actions:
  - action: light.turn_on
    target:
      entity_id: light.living_room
```

### Updating from 0.4 or older

Until 0.4 the entities had Dutch names (Toets, Knop, Akkoord, Regelaar, Schermtekst, Deurbel, Klaar, Symfonie). Home
Assistant knows an ESPHome entity by its name, so after the update it adds new ones. If you use the old ones in an
automation or on a dashboard, choose the new ones there. You can delete the old ones once they are unavailable.

The house symphony keeps working as it is: its event, its actions and the blueprint's settings have not changed. To get the
blueprint's texts in English too, choose **Re-import blueprint** in Home Assistant.

## The house symphony

![The house on the screen](img/screen-huis.png)

Your house as music. **The power use sets how intense the piece is, and every light that is on is a player.** You choose
from five symphonies. The keys switch your lights, the knobs dim them, and the screen shows how your house is doing.

### Setting it up

The link with your lights is in Home Assistant, not in the firmware. So a fresh installation is empty.

1. [Add the blueprint to Home Assistant](https://my.home-assistant.io/redirect/blueprint_import/?blueprint_url=https%3A%2F%2Fgithub.com%2FSimonVanherweghe%2Ffm1%2Fblob%2Fmain%2Ffirmwares%2Fesphome%2Fhomeassistant%2Fhuissymfonie.yaml).
2. Make an automation from it and choose your lights, knobs, power use and what goes on the screen. Whatever you leave empty
   does nothing.
3. Save. Within half a minute the house appears on the FM-1.

You do not have to choose the FM-1 itself if you have only one. To change something later, use the same automation; the
FM-1 follows by itself.

**With a preset file:** the filled-in automation is plain text. Choose **Edit in YAML** in the editor to keep it or to paste
one. It holds the names of your lights, so think before you share it. The settings have Dutch keys; keep them as they are.

```yaml
alias: House symphony
use_blueprint:
  path: SimonVanherweghe/huissymfonie.yaml
  input:
    lampen: [light.kitchen, light.dining_table]  # white keys, up to 16
    zwart: [light.all_lights, scene.movie]       # black keys, up to 11
    regelaars: [light.dining_table]              # K1 to K4
    verbruik: [sensor.power_use]                 # in W or kW
    rust: 200                                    # W: the music is at its calmest
    storm: 5000                                  # W: the music is at its wildest
    status:                                      # up to 6 values on the screen
      - naam: Outside
        entiteit: weather.home
```

### Playing

| What | Does |
| --- | --- |
| PLAY | Starts and stops the symphony. In Home Assistant that is the switch **Symphony** |
| White keys | A light each, from left to right. The key lights up when the light is on, and you hear its instrument |
| Black keys | A group, scene or script |
| K1 to K4 | Dim, or set a speaker's volume, a blind, a fan |
| Turning PRESET, or SEL | Chooses another symphony |
| Turning SELECT | Shows which light is on which key, and which instrument it plays |
| HOME | Switches between the house and the ordinary screen, where the keys and chords are the entities above again |

![Which light is on which key](img/screen-lampen.png)

### Choosing the symphony

![Choosing a symphony](img/screen-symfonie.png)

Turn **PRESET** or press **SEL** while the house is on the screen. The music fades for a moment and goes on in the new
symphony. The FM-1 remembers your choice.

| Symphony | Sound |
| --- | --- |
| Night Light | Slow and wide: piano, harp, strings and flute |
| Clockwork | Short patterns on marimba and piano that slide past each other |
| Neon City | Synths, a driving bass and a drum machine |
| Blue Room | Jazz with swing: vibraphone, walking bass, electric piano and brushes |
| Winter Waltz | Three beats: music box, pizzicato, orchestra and bells |

### The music

**Every light is a player.** In each symphony it has its own instrument and its own role: the melody, an answer to it,
chords, broken chords, the bass or the drums. Turn SELECT to see which light plays what. When a light goes on, its player
joins in with a run. When it goes off, the player drops out. The brighter the light, the louder.

The players listen to each other:

- The melody is made by all the lights that are on. So another combination gives another melody.
- When two lights have the melody, they take turns, play together, or one follows the other in canon.
- A light with an answer waits for a silence and then repeats the end of the melody.
- When nothing changes in the house, the melody still changes little by little. The chords and the key change too.

A white bar above a key shows that the light is playing now. With many lights on, they take turns. When all is dark, the
house itself goes on playing softly.

The power use sets the tempo, how open the sound is, how many players play at once, and which movement plays:

| Movement | Intensity | Sound |
| --- | --- | --- |
| I Nocturne | up to 25 % | Few players, a lot of space |
| II Andante | up to 55 % | A quiet ensemble |
| III Allegro | up to 80 % | Busier melody and rhythm |
| IV Storm | from 80 % | Almost everyone plays, with full drums or timpani |

A new movement always starts at the beginning of a phrase, so up to twenty seconds after the change. If the FM-1 runs short
of computing power, for example together with a Bluetooth speaker, it leaves out a few notes by itself.

### Privacy

The names and states of your lights come over your Wi-Fi and stay only in memory until you switch the FM-1 off. They are
not in the firmware and are not saved. Because the connection is not encrypted, anyone on your Wi-Fi can see them.

## On a Bluetooth speaker

![A speaker connected](img/screen-speaker.png)

The FM-1's sound can go to a Bluetooth speaker or headphones, while the Wi-Fi and Home Assistant stay connected. **This is a
trial:** Wi-Fi and Bluetooth share one antenna, and together they have not been tested on a real FM-1 yet. So the sound may
stutter, or the connection with Home Assistant may drop for a moment.

1. Put the speaker in pairing mode. Its manual tells you how.
2. Press **GLO** for the networks and **GLO** again for the speakers. After a few seconds they are in the list.
3. Pick yours with **SELECT** and press **SEL**. The first time this can take half a minute.
4. When it says **Playing on the speaker**, press **HOME** and start the symphony with PLAY.

| What | Does |
| --- | --- |
| SEL on the speaker that is playing | Disconnects it |
| OCT- | Forgets the speaker |
| BT next to the name at the top | The sound goes to the speaker. In red: it dropped out and the FM-1 is trying again |

- While the speaker plays, the FM-1 itself is silent. MASTER also sets the volume on the speaker.
- You hear everything up to half a second later. That is fine for the symphony, but not for playing yourself.
- The FM-1 remembers four speakers, but does not connect by itself after switching on. That way it does not take over your
  speaker. Press GLO twice and then SEL; the last speaker is at the top.
- If the speaker drops out, the FM-1 keeps trying for a good two minutes. After that Bluetooth goes off.
- A speaker that only works over Wi-Fi will not work.
- Does it stutter? Move the FM-1 closer to the speaker and to your router. If that does not help, disconnect the speaker:
  then the antenna is all the Wi-Fi's again.

## Good to know

- **The connection with Home Assistant is not encrypted yet.** Anyone on your Wi-Fi can read along and control the FM-1. So
  use it on your home network, and not for things like a door lock or an alarm.
- Bluetooth MIDI is off in this firmware. Bluetooth is only for a speaker, and is off as long as there is none.
- After switching on, the knobs are at 0, the text is empty and the symphony is not playing.
- A Screen text takes the place of the power use and the status. Empty it to see the house again.
- Update with the installer, not from Home Assistant or the ESPHome dashboard.
- The keys sound softly as you play. MASTER sets the volume.

## Changing it yourself

The names, the entities and the rest are in `firmwares/esphome/esphome.yaml`, an ordinary ESPHome file. After a change
GitHub builds the firmware again. Many parts of ESPHome that need no hardware of their own should work, but only what is
here has been tested. Never put a password or a key in that file, because it is public.

## Licence

ESPHome is GPL-3.0, and so this firmware as a whole is too. The source code is on
[GitHub](https://github.com/SimonVanherweghe/fm1/tree/main/firmwares/esphome). lwIP is by the Swedish Institute of Computer
Science (Adam Dunkels and others), under a BSD licence; the text is in
[port/lwip/COPYING](https://github.com/SimonVanherweghe/fm1/blob/main/firmwares/esphome/port/lwip/COPYING).
