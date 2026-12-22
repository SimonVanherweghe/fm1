# BEATit: manual

BEATit makes music from your body. Your Garmin watch or heart rate strap sends its data to your M-VAVE FM-1 over
Bluetooth. **Your steps set the tempo. Your heart rate sets how many layers play.** Run faster and the beat speeds up. When
your heart rate climbs, drums, bass and melody join in.

![While running](img/screen-lopen.png)

It works without a sensor too: press **REC** for a demo with a simulated runner, or set the tempo and the layers yourself.

## Connecting a Garmin

BEATit was made with the Forerunner 265 in mind. It works with watches that have the *Virtual Run* activity.

1. Choose the **Virtual Run** activity on the watch. If it is not in the list, add it first.
2. Press **GLO** on the FM-1. After a few seconds your watch is in the list.
3. Pick it with **SELECT** and press **SEL**.
4. Start the activity on the watch. The music starts by itself at the first heartbeat.

![The sensors nearby](img/screen-verbinden.png)

**Broadcast Heart Rate** works too. It sends only your heart rate, no steps, so the tempo then follows your heart. On the
Forerunner 265 this should go over Bluetooth. Older Garmins only use ANT+ for it, which the FM-1 cannot receive.

If the watch is already connected to an app such as Zwift, close that app first.

## Connecting a heart rate strap

A Coospo or another strap with standard Bluetooth heart rate works the same way: put it on, press **GLO**, pick it and
press **SEL**. A strap sends no steps. The tempo then follows your heart itself: 96 beats a minute becomes 96 bpm.

BEATit remembers your last sensor and connects to it by itself the next time. One sensor can be connected at a time.

## What you see

- **The heart** beats at your heart rate, in the colour of your effort: blue is easy, red is all out.
- **Tempo**, with what sets it below: your steps, your heart, or your hand.
- **The six layers**. A coloured block is playing. A coloured line means that layer joins in the next few bars.
- **The graph** shows your heart rate over the last ten minutes.

| Layer | From (share of your maximum heart rate) |
| --- | --- |
| PAD, with a soft heartbeat | always |
| KICK and bass | 50 % |
| HATS | 60 % |
| SNARE and the full bass line | 70 % |
| ARP | 80 % |
| LEAD | 90 % |

So set your maximum heart rate with **K3** first. It starts at 185.

When you stand still, the beat drops out after three seconds and the pad remains. Move on and everything comes back. If the
connection drops, the music plays on at the last tempo until the sensor is back.

## Buttons

| Button | What it does |
| --- | --- |
| PLAY | Starts and stops the music |
| GLO | Connects a sensor |
| SEL | On that page: connects the sensor you picked, or lets it go |
| REC | Demo: a simulated runner, 100 seconds long |
| SEQ | Switches between *follows you* and *by hand* |
| SELECT, ALGO | Style: RUN BEAT, DRUM+BASS, SYNTHWAVE, DISCO |
| PRESET | Key |
| K1 | Tempo, by hand (50 to 200) |
| K2 | Layers. When they follow your heart rate this is an extra: 3 fewer to 3 more |
| K3 | Your maximum heart rate |
| K4 | Volume of the keys. On the connect page: how the steps are counted |
| Keys | Play along: every key fits the key of the music. White is melody, black is bass |
| OCT- / OCT+ | Octave of the keys |
| SAVE | Saves the settings |
| FX | Overview of the buttons |
| MASTER | Volume |

## If something is wrong

| Problem | What to do |
| --- | --- |
| Your watch is not in the list | Is Virtual Run or Broadcast Heart Rate on? Is no other app connected to it? |
| The tempo is half or double your steps | Some sensors count only one foot. BEATit usually notices by itself. If not, set *STEPS* to DOUBLE or AS SENT with K4 on the connect page |
| Too few layers join in | Set K3 (maximum heart rate) lower, or K2 higher |
| "no heart rate found" | This device does not send standard heart rate or steps |

## Good to know

- The music follows the *number* of steps per minute, not each step. So the kick does not land exactly on your foot.
- A sensor sends an average about once a second. BEATit lets the tempo glide towards it.
- BEATit is not a medical device. Listen to your body when you exercise, and to the traffic when you are in it.
