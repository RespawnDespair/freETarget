# Acoustic target on an ESP32-S3

Shoot an air rifle at a paper card and see on your phone where you hit. Four cheap microphones hear the pellet go
through the paper; an ESP32-S3 works out the place from the differences in time, makes its own WiFi and serves the
page. No app, no internet, no laptop.

| While shooting | New card | Finished card |
|---|---|---|
| ![Card with numbered dots, last shot and total](pictures/shoot.png) | ![Choosing a card](pictures/new-card.png) | ![An old card with its score](pictures/finished-card.png) |

It is accurate to a few mm, not to tenths: good for practice, not for a competition.

**Status, 2 January 2027.** The standard microphone is now the INMP441. On the last four cards, 17 of 20 places were within
1.5 mm of the hole and the other three within 3 mm, with a laptop doing the arithmetic. This firmware does the same arithmetic
itself and gives the same answers for the recordings of those shots. **It has not run on a board with these microphones yet.** See
[What is proven and what is not](#what-is-proven-and-what-is-not) before you build one.

## Safety

- Pellets come back. During our tests a flattened one did, from the steel of the pellet trap. Wear eye protection,
  also as a spectator, and keep more distance than you think you need.
- The page says something about the target, never about the range. "Stopped" does not make it safe to walk forward.
- Unload before anyone changes a card.

## Parts

| | |
|---|---|
| 1 × ESP32-S3 DevKitC-1 **N16R8** | 16 MB flash and 8 MB PSRAM; the firmware is built for exactly this version |
| 4 × INMP441 microphone module | a small digital microphone; nothing to tune. Or 4 × KY-037, see [With KY-037 microphones](#with-ky-037-microphones) |
| wires, a USB-C supply | a phone charger will do |
| a frame, a card holder, a pellet trap | the microphones must sit in one plane, just behind the card |

## Wiring

| Microphone, seen from the front | `SCK` | `WS` | `SD` | `L/R` | `VDD` | `GND` |
|---|---|---|---|---|---|---|
| 1, top left (N) | GPIO 15 | GPIO 16 | GPIO 17 | GND | 3V3 | GND |
| 2, top right (E) | GPIO 15 | GPIO 16 | GPIO 17 | 3V3 | 3V3 | GND |
| 3, bottom right (S) | GPIO 15 | GPIO 16 | GPIO 18 | GND | 3V3 | GND |
| 4, bottom left (W) | GPIO 15 | GPIO 16 | GPIO 18 | 3V3 | 3V3 | GND |

- **3.3 V, never 5 V.**
- The four share `SCK` and `WS`. The firmware drives those two at the highest strength; at the normal one, two of our four
  microphones gave noise.
- The sound hole is the microphone. Point it at the card, and measure the sizes of your frame from that hole.
- Settings, Target, Test microphones: clap close to each corner. That corner must light up.

## Frame

The microphones sit on the diagonals of a square opening, all at the same depth behind the card. Two layouts have a
button in Settings, Target; for another one, fill in your own sizes.

| | Test frame | Test frame, KY-037 | Box |
|---|---|---|---|
| Microphone to the one opposite | 260 mm | 260 mm | 260 mm |
| Card to microphones | 8.5 mm | 13 mm | 13 mm |
| Opening | 130 mm, square | 130 mm, square | 140 mm, square |
| Corner order | `NESW` | `ENSW` | `NESW` |

Only the test frame has been shot at; the sizes of the box come from its drawing. All shots with the INMP441 were worked out with 8.5 mm;
13 gives the same accuracy. Errors in these sizes become errors on the card, so measure your own frame.

### Measured per microphone

No two microphones sit equally far from the centre: the legs of a bent KY-037 differ, for example. One microphone 1 mm nearer
than the target thinks shifts a shot by about 0.5 mm (calculated). If your frame has a measuring line at every corner, you can tell the target:

1. All four lines are equally far from the centre, and farther out than the microphones. Fill in that distance in Settings, Target, under Frame.
2. Measure from the front of each microphone to its line, and fill in the four numbers. N is top left, E top right, S bottom right, W bottom left,
   seen from the front. This does not depend on the corner order of the inputs.
3. The page shows the distance each microphone now counts with. More than 25 mm from half of the microphone distance is refused.
4. Start a new card and align again: the old correction may have made up for the same difference.

A field left empty means not measured; that microphone keeps half of the distance to the one opposite. Choosing another frame clears the measurements.
Not shot at yet: so far this is proven by calculation only.

## What counts as a shot

A pellet overloads all four INMP441: every shot so far gave at least 119 dB at each of them, and they can not go past 120. The target
counts a sound only when all four reach 118 dB.

- Not counted: hanging up a card, talking, taps with a pen, and two shots without a pellet (the softest microphone had 112 and 115 dB).
- The page with the microphone test shows how many sounds were too soft. Do your shots end up there, for example with a lighter rifle or
  from farther away? Then this limit is wrong for you: it is `SHOT_DB` in `src/core/waves.cpp`.
- Shot from about 4 m in a shed. Other distances, other rifles and outdoors have not been tried with these microphones.

## With KY-037 microphones

The first version of the target used these: cheaper still, but each has to be tuned with a screw. Build the firmware for them with
`./build.sh --ky037`. Changing from one kind to the other sets the corner order and the depth of the frame again, and clears Align.

| Microphone, seen from the front | `D0` to | `+` to | `G` to |
|---|---|---|---|
| top left (N) | GPIO 4 | 3V3 | GND |
| top right (E) | GPIO 5 | 3V3 | GND |
| bottom right (S) | GPIO 6 | 3V3 | GND |
| bottom left (W) | GPIO 7 | 3V3 | GND |

- **3.3 V, never 5 V:** `D0` goes straight into the ESP32. `A0` stays free; you need it for tuning.
- **Wired like this table? Then set the corner order to `NESW`** (Settings, Target). This version starts with `ENSW`,
  because N and E were swapped in our own test frame.

Tuning matters more than anything else. Too sensitive, and a microphone reacts to the bang of the rifle.

1. Power the module with 3.3 V. Measure the voltage between `G` and `A0`, not `D0`, in silence.
2. Turn the screw until the switching LED only just goes out. That is the turning point; ours were at 1.66 to 1.70 V.
3. Turn further to about **2.0 V**. `D0` is now low in silence and goes high with a sound.
   On that setting our microphones recorded every shot; one of the four was at 2.1 V.
4. On the page: Settings, Target, Test microphones. Snap your fingers near each corner. The right corner must light up.

Further from the turning point is less sensitive. The page warns when a microphone keeps hearing something, or misses
three shots in a row that the others heard.

## Building the firmware

With [arduino-cli](https://arduino.github.io/arduino-cli/) and version **4.0.0** of the ESP32 core by Espressif
(`arduino-cli core install esp32:esp32@4.0.0`; add Espressif's board address first if it is not found):

```sh
./build.sh --upload              # four INMP441
./build.sh --ky037 --upload      # four KY-037
```

That is the way it was made and tested. The Arduino IDE should work too, but nobody has tried it: open `target.ino`,
choose *ESP32S3 Dev Module*, flash size 16 MB, PSRAM *OPI PSRAM*, and leave `partitions.csv` in the folder. That gives the version
for the INMP441.

Use the USB socket marked `COM` or `UART`. If the upload does not start, hold `BOOT`, press `RST`, and let go.

## First use

1. Give the target power. Within a few seconds there is a WiFi network called `FET-TARGET`, without a password.
2. Join it. Your phone may complain that there is no internet: stay connected.
3. Open `http://192.168.10.9`. On some phones `http://target.local` works too.
4. In Settings, choose the language at the top, and your frame (Target). Where the print is on your paper is under Card types.
5. **Anyone in range can operate an open target.** Set a password in Settings, Target if that bothers you.
6. Press New session: who is shooting, each with a weapon and a card, and the temperature. Add your weapons there: the
   calibre counts in the score. Press Begin, hang up the first card, press Start, and shoot.
7. After five shots: are all dots off in the same direction? Use Align (Settings, Target), and drag them onto the holes.

Good to know:

- Wrong type of card on the screen? Tap its name under the card and choose another. The shots stay and are counted again.
- **Wait until the shot is on the phone, and then one second more.** After each shot the target saves it and waits for
  silence. It misses a shot fired in that time. With the KY-037 that usually took 0.8 s, and 1.9 s at most; not measured yet with the INMP441.
- A dot with a question mark is uncertain and does not count until you tap it and say so.
- "No position" means that the target heard a shot but does not trust the place. It never guesses.
- Everything is kept on the target, not on the phone, and is meant to survive a power cut (tested with resets so far).
- **The target is also deaf for a moment when someone opens History or saves something on another phone.** Do that between turns.
- A card holds 100 shots. Then the target stops and asks for a new card. Press Stop when you leave it on without shooting:
  every loud noise counts as a shot without a position.
- Several people taking turns each have their own card and weapon, which change along when you switch.
  An empty card becomes the same kind as in the turn before. Set the shots per turn in New session, and the target says who is next. Someone who comes later: Settings, Shooters.
- The next time, New session is filled in as it was. Begin moves the open cards to the history.

## Adding a card

Two cards are included: 12 rings on 14 × 14 cm, and the official 10 m air rifle card. For another ring card: Settings,
Card types, Add a ring card.

1. Fill in the size of the paper, and the points and size of the outer and the inner ring. Measure across the whole ring.
   The rings in between are evenly spaced by themselves; is one different, fill in its size under Rings in between.
2. More than one target on the card? Choose the number and drag each one to its place, or measure its centre from the
   left and the top edge.
3. The page warns when a ring lies outside the opening of your frame: the target does not measure there.

A card can be saved as a file, for someone else to read in on the same page. There is room for 20 cards of your own.
Under Compare with a photo your rings are drawn over a photo of the card, to see whether they lie on the print.

For planes, discs, animals and other figures: Settings, Card types, Add a card with figures.

1. Fill in the size of the paper. Take a photo of an empty card, straight from above and in even light, and put the four
   circles on the corners of the paper. The page straightens the photo. A small copy is kept
   with the card and shown on every phone, also with old cards.
2. Tap each figure. Its outline is found by itself, from the print around your finger. Adjust the outline by dragging its
   points, or draw a figure yourself.
3. Fill in the points printed on each figure. A shot counts when the edge of the hole touches the figure; beside all
   figures is 0. Only hit or miss? Give every figure 1 point.

Cards with several targets or with figures work in the drawing and the score, but have not been shot at yet.

To build a card into the firmware, put its file in `web/cards`, its name, which is also its `id`, in
`web/cards/index.json`, and run `python3 tools/build_web.py`, `tests/run.sh` and `./build.sh --upload`.

## Two targets next to each other

Two complete targets, each with its own ESP32, microphones and frame, can be shown on one tablet, also without any other WiFi.
You shoot in turns, or both at the same time: a choice in Settings, Target, on the page of the leader. In turns is the default: only one target listens
at a time, because it would hear the shots at the other one too.

1. Put the same firmware on both, and give them power.
2. Choose which one leads. Join the WiFi of the **other** one, and open its page.
3. Settings, Target, Second target, Let this target follow another. Fill in the name of the leader (what comes after `FET-` in its WiFi),
   its password if it has one, and a different name for this target. Press Link. It restarts.
4. Join the WiFi of the leader with your tablet and open the page as usual. Both cards are there. On a phone two buttons choose the card.

| | |
|---|---|
| White | this target listens: shoot |
| Green | your shot is counted; the turn passes when it is quiet, after 1.3 s at the earliest |
| Red | this target does not listen: not your turn, stopped, no connection, or a sound without a position |

- **Red does not mean safe.** Nor does Stop both. Agree with each other before anyone walks to the cards.
- A shot fired while your target is red does not count there, and the other target may hear it.
- A slammed door can end a turn as well. Give turn hands it back. Shots per turn is a setting of the leader.
- Each target keeps its own shooters, weapons, card types and old cards. Copy a card type by saving it as a file. History and Settings have two
  buttons at the top to choose the target.
- No connection? No shots are lost. The second target stops listening within 3 seconds, and opens its own WiFi again after 15.
  The leader can shoot on alone.
- In turns there is one rare exception to "only one listens": when the leader restarts during the turn of the second, both may listen for about 2 seconds.
- Changing the name or password of the leader? Unlink first (Settings, Target), and link again afterwards.

**At the same time** both targets listen, and they tell each other when they placed a shot.

- A sound without a position disappears if the other target placed a shot at that moment. Otherwise it appears after 3 seconds as "no position": it can be your own miss.
- Both placed a shot at the same moment? That was probably the bang of a rifle. Both are "uncertain" and do not count, unless you tap the shot and say so.
- Two shots within about half a second: one of them can be missed. Longer when the target was saving a shot of its own: up to 1.9 seconds.
- Without connection the second target stops listening here as well. The leader goes on alone, and then shows every sound.

## Existing freETarget programs

The target understands the messages of freETarget over TCP port 1090 and over USB at 115200 baud: `?` for the settings,
`{"X_OFFSET":-1.7}` to change one, `ECHO`, `VERSION`, and it sends every shot. No program has been tried with it yet.

## Tests

| | |
|---|---|
| `tests/run.sh` | everything that needs no board: a C++ compiler, Python 3 and Node |
| `node tests/fake_target.mjs` | the page without a board, on `http://localhost:8080`; add shots with `/fake/shot?x=10&y=-5` |
| `node tests/page_test.mjs` | walks through the page in Chrome |
| `node tests/duo_test.mjs` | the same for two linked targets on one page |
| `tests/test_api.py --host <address>` | talks to a real target; not while someone is shooting |
| `tools/play_recordings.py`, `tools/reset_test.py` | plays recorded shots on the board, after `./build.sh --playback --upload` |

The last two need pyserial, for example `uv run --with pyserial python tools/play_recordings.py`. A playback build is for the KY-037 and
listens to GPIO 10 to 13 instead of the microphones: put the ordinary firmware back before shooting.
`--home` makes a build that joins your own network, with the name and password from `wifi_test.h`:

```c
#define TEST_WIFI_SSID     "name"
#define TEST_WIFI_PASSWORD "password"
```

The arithmetic has a reference in Python, and the C++ version must give the same answers: `waves.py` in `../four_mics` for the INMP441,
`shot_analysis.py` in `../shot_test` for the KY-037. `waves.py` also opens the recordings that you download from the page.

## What is proven and what is not

| | |
|---|---|
| INMP441: measuring and arithmetic with a laptop | the last four cards, 2 January 2027: 17 of 20 places within 1.5 mm of the hole, the other three within 3 mm, recalculated with the present rules. Some of those rules were made on these same shots |
| INMP441: this firmware, on a computer | the same outcome as the reference for all 30 recordings, and places within 0.3 mm of it on the card. The part that listens was run against pretended microphones, with 20 real shots |
| **Not proven: this firmware on a board with INMP441** | it compiles; it was never started with them |
| **Not proven with INMP441** | farther than about 4 m, outdoors, other rifles, shots close to a torn hole, and the bottom right corner |
| KY-037: measuring and arithmetic with a laptop | 33 pellets: every shot was heard. On three cards, 20 of 22 places within about 3 mm, recalculated afterwards with the correction that was designed on some of those same shots |
| KY-037: timing next to WiFi, with played recordings | 200 of 200 within 1 µs with four busy visitors on the page, measured before the rest of the firmware was built |
| KY-037: the whole firmware, with played recordings | all 56 recordings get the right outcome and place |
| Keeping everything | 12 of 12 resets while the raw recording was being saved lost nothing. A reset while a card itself is written is only tested on a computer |
| The page | in Chrome in two phone sizes; looked at and approved by Jelle |
| **Not proven: shooting with this firmware** | no live pellet yet |
| **Not proven: two real targets next to each other** | the turns are tested on a computer, also with lost and late messages; no second ESP32 has been tried |
| **Not proven: shooting at the same time** | by calculation a shot at a target 0.3 to 3 m to the side is never taken for a hit (33 real recordings, moved in time). Not measured outdoors |
| **Not proven: its own hotspot** | all tests so far used a home network |
| **Not proven: pulling the plug, other apps, the box** | |
| Known limit, INMP441 | twice in 29 shots a microphone took a loud wave just before the impact. The target corrects that when exactly one microphone explains it, and says so: 1.6 and 2.8 mm off, instead of 17 and 19 |
| Known limit, KY-037 | a pellet through the plastic edge of the card holder was once reported as a good hit, 2 cm off |

Design and reasons: [docs/superpowers/specs](../../../docs/superpowers/specs/2026-12-28-target-firmware-design.md).
Based on [freETarget](https://github.com/ten-point-nine/freETarget) and the
[minimalist version by Stoeckli](https://github.com/stoeckli/freETarget). ArduinoJson is by Benoit Blanchon (MIT).
