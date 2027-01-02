# Target firmware: design

Status: **approved by Jelle** (28 December 2026), with one change made at approval: each shooter has their own card.

**Changed on 2 January 2027** (decided by Jelle): the INMP441 is the standard microphone, the KY-037 stays as a second build. See
[INMP441 microphones](#inmp441-microphones). Where this document describes measuring, it means the KY-037.

Own firmware for an acoustic air-rifle target: an ESP32-S3 with four microphones, its own
WiFi hotspot and a phone page. The housing is a separate project (`e-target` in the workshop-designs
repository); this document only covers what runs on the board and on the phone.

## Intent

Shoot at a paper card and see on your phone where you hit and what it scored, without a laptop.
Put the target down, plug in USB-C, join its WiFi, shoot.

The measuring principle is proven. On 28 December 2026, 33 pellets were fired at four cards with a
MacBook doing the arithmetic. No microphone missed a shot. On cards 1 to 3, 20 of 22 positions are
within about 3 mm when recalculated with the latest software. Six of those 20 were rejected or more than 1 cm off at the
moment of shooting; the correction was designed on those same six, and then worked live on two other shots. Card 4, shot from 8 m, was within about 2 mm
until the paper was shot to pieces, without any correction.
This project moves that result into the target itself and makes it pleasant to use.

## Goals

What Jelle asked for:

- Choose the card you are shooting at, on the phone.
- Start a new card, and look back at old ones with their date and score, on the phone.
- Several shooters who take turns, typically one magazine each. **The paper card is changed between turns.**
- Change settings.
- Tell the target to **stop measuring**, for example while hanging a card.
- Support many cards eventually: 14 x 14, 17 x 17, cards with one target, cards with five targets, silhouettes.
- Let users **add their own card**.
- **Others must be able to rebuild it.**
- Interface switchable between English and Dutch. English for now, also in the design.
- Own firmware, extended with what is useful from the existing freETarget projects.

### Non-goals

- Competition-grade scoring. The accuracy measured so far is millimetres, not tenths.
- An app to install. The page is served by the target.
- Internet, accounts or a cloud service.
- PDM or I2S microphones (parked by Jelle).

### Anti-goals

- **Showing a position it does not trust.** A shot that cannot be placed is shown as "no position", never as a guess.
- **Losing a card** because a phone fell asleep, a page reloaded or the power dropped.
- **A target only its maker can operate:** no serial console needed for normal use.
- **Light mistaken for safety.** The light says something about the target, never about the range.

## Approaches

| | For | Against |
|---|---|---|
| **1. Own firmware, freETarget messages** (chosen by Jelle) | Built around the KY-037 and our correction; phone page and card files as wanted | More to write |
| 2. Convert the official ESP32-S3 firmware | OTA, match timers and more already exist | Written for its own board with external clocks and counters: its core would have to be replaced. Page is a fixed 1183 x 767 canvas; card list is fixed, ten equal rings, no silhouettes |
| 3. Minimalist firmware plus an existing app | Least work | No iPhone version, and no own cards |

## Stages

Each stage is usable by itself and gets its own plan. **This document specifies stage 1 completely.**
Stages 2 to 4 are described far enough to keep stage 1 from blocking them; each gets its own design first.

1. **Shooting without a laptop**, on the present test frame: measure, hotspot, phone page.
2. **Cards**: add your own from a photo, share them, several targets, silhouettes.
3. **The box**: light, paper feed, button, status screen.
4. **Rebuilding**: install from a web page, update over WiFi, guided microphone set-up, build guide.

## Stage 1: shooting without a laptop

### Hardware

ESP32-S3 DevKitC-1 N16R8. KY-037 modules on 3.3 V, `D0` to GPIO 4, 5, 6 and 7.

| | Test frame (default in stage 1) | Box (stage 3) |
|---|---|---|
| Microphone to opposite microphone (`SENSOR`) | 260 mm | 260 mm |
| Card or strip to microphone plane (`Z_OFFSET`) | 13 mm | 13 mm |
| Opening | square, 130 mm | square, 140 mm, corners R15 |
| Corner order of GPIO 4..7 (`MIC_ORDER`) | `ENSW` | `NESW` |

The microphones sit on the diagonals. Seen from the front: N top left, E top right, S bottom right,
W bottom left. Coordinates are mm from the centre, x to the right, y up.

### Measuring

The method is that of `Software/ESP32/shot_test`, which recorded every shot above:

- Core 1 does nothing but measure. It polls the four pins in one register read with its interrupts
  off, in slices of 20 ms. After the first change it records every change for 100 ms, on one clock.
- An output counts as active until it has been idle for 20 us, because the LM393 chatters at over 1 MHz near its threshold.
- After a recording the target is deaf until all four outputs have been quiet for 300 ms. Quiet means low: with the microphones
  tuned as in the KY-037 notes, `D0` is low at rest and high on sound. (`shot_test` accepts any steady level as quiet; the Fault state below needs this stricter rule.)
- WiFi, web server, storage and later the lights and motor run on core 0.

MCPWM hardware capture is the obvious alternative and was measured to be jitter-free. It is **not**
used: an earlier sketch with it (`mic_test`) lost edges, because chatter overwrote the captured time
before the interrupt had read it. The polling method has real shots behind it.

**First thing to prove in the plan:** that core 1 still times correctly while core 0 serves the page to two phones. The board can
test this without shooting: play stored recordings out on spare pins, feed those to the measuring code, and compare. Requirements, over 200 playbacks:

- The first edge of every microphone, and every later pulse that follows more than 25 us of quiet, is within 1 us of the recording. Shorter gaps and
  the ends of pulses are not compared: the stored recordings have already been through the 20 us rule, so they cannot come back identical.
- `judge_first` gives the same outcome for the playback as for the original, with positions within 0.5 mm.
- No restart during those 200 playbacks, about half an hour, with WiFi on. `shot_test` restarted once by itself on 27 December ("Interrupt wdt
  timeout on CPU0"). The cause is unknown; a touched cable cannot be excluded. Jelle considers a test of many hours overkill.

If this fails, stop and reconsider the measuring method before building on it.

In normal use the target counts restarts it did not ask for, with their reason, and shows them on the microphone page. If it ever happens, it is back within 5 s with the same card.

**Writing to flash** halts both cores for a moment, so the target only writes while it is not listening: in the quiet time after a shot, or in a
short announced pause (at most 0.5 s) when someone changes something on the page. A sound during that pause is not recorded.

### Calculating

`shot_analysis.py` (`judge_first`, `locate`, `repair`) is the reference. The firmware is a C++ version of the same rules:

1. The first rising edge of each microphone is the shot. All four must fall within 1.1 ms.
2. Least-squares position from the four times. The leftover error (residual) says whether they agree.
3. If the residual exceeds 1.5 mm, assume one microphone fired too early: try its next pulses, at most
   four and at most 300 us later. Keep the outcomes inside the opening with a residual of at most 1.5 mm. If they all lie within 5 mm of the best one, use the best; otherwise do not guess.
4. If something fired more than 1.1 ms before the loudest sound, the microphones are too sensitive: no position.
5. A position more than 10 mm outside the opening is never a hit, however well the microphones agree.
6. Speed of sound: 331.3 + 0.606 x temperature (m/s). The temperature is a setting. Being 10 degrees off
   shifts a hit 40 mm from the centre by about 0.7 mm. The chip's own sensor measures the chip, not the air, and is not used.

The outcome for the user:

| Outcome | When | On the page |
|---|---|---|
| **Hit** | residual at most 1.5 mm, inside the opening | dot and points |
| **Hit, corrected** | step 3 succeeded | dot and points, marked "corrected" |
| **Hit, uncertain** | residual 1.5 to 4 mm, no correction found | hollow dot with "?", **not counted**; tap it to count its points after all |
| **No position** | anything else heard by at least two microphones | in the list with the reason, no dot, no points |
| *(ignored)* | one microphone only | only counted on the microphone page |

An uncertain hit is not counted by itself because two of them on card 3 turned out to be more than a centimetre off.

This part is plain C++ without Arduino code, so it also compiles on a computer. **Requirement:** for every
recording from 27 and 28 December, the C++ and Python versions give the same outcome and positions within 0.1 mm.
The recordings are copied into this repository, so others can run the tests.

Known limit: a pellet through the plastic edge of the card holder was once reported as good, about 2 cm off. Four microphones cannot always see that.

### INMP441 microphones

Decided by Jelle on 2 January 2027, after six series of shots with `Software/ESP32/four_mics`. Nothing to tune, and a recording of the sound itself
instead of only the moments at which an output switched. `build.sh` makes this version; `build.sh --ky037` makes the other one.

| | INMP441 | KY-037 |
|---|---|---|
| Listening | `measure_i2s.cpp` | `measure.cpp` |
| Judging | `waves.cpp`, after `four_mics/waves.py` | `analysis.cpp`, after `shot_test/shot_analysis.py` |
| Least squares, outcome from the residual, inside the opening | `geometry.h` | the same |
| Everything after that: cards, score, two targets, page | the same | the same |

**Listening.** SCK on GPIO 15 and WS on 16 for all four, data of N and E on 17, of S and W on 18. 48 kHz, 20 ms before and 60 ms after the first
loud moment.

- One I2S controller takes two microphones. The second one runs on the clock of the first but can start some samples later, and one sample is 7 mm.
  So at the start and after every sound both listen to the wire of N and E for a moment; equal to the last bit gives the difference. Changed since
  the last time? Then that sound has no position.
- SCK and WS need the highest output strength. At the normal one two of the four gave noise.
- The interrupt keeps the last 171 ms and must stay in internal memory, because it also runs while the flash is being written.

**Judging.** A pellet overloads all four, and some 5 ms of softer sound comes before the impact.

1. At least 118 dB at all four, or it is no shot. 29 shots gave 119 dB or more everywhere; everything else stayed under 115 at the softest of the four,
   taps with a pen up to 118. Three at shot strength and the fourth silent: a shot without a position, so that a broken microphone is noticed.
2. Low tones out (under 480 Hz). The start is the first time the wave goes down past about half of the full scale.
3. That is done at five levels, 0.35 to 0.55. The middle of the levels at which the four agree within 1.5 mm; if there are none, within 4 mm.
4. Do they agree at no level? Then each microphone in turn may take its next wave. It counts only if exactly one microphone explains it, and is marked
   corrected. Choosing freely between waves is not allowed: some wrong place then nearly always fits.

Step 3 was made stricter while building this: a ricochet beside the card sat on the edge of becoming a corrected hit 30 mm away from where two levels placed it.
It now stays without a position, also when the same recording is up to 9% softer.

**Requirement:** the same outcome as `waves.py` for every recording of 2 January, and places within 0.3 mm on the card. Not equal, because an overloaded
microphone also gives tones near the highest that 48 kHz can hold, and the two versions fill in between the samples in another way.

**Another kind of microphone on the same board:** the target remembers for which kind the settings were made. At the first start with the other kind it sets the
corner order and the depth of the test frame for that kind, and clears Align and what was measured per microphone. Cards, shooters and history stay.

**Depth.** The INMP441 shots were all worked out with 8.5 mm from card to sound hole, on the test frame. The drawing of the adapters says 13.
It hardly matters: with 13 the same 20 shots come out just as close to their holes, 0.9 mm on average either way. The depth in the box has not been measured.

**For the main circuit board:** it needs four pins for these microphones. In the design of the box 16, 17 and 18 are taken by the light, the button and the
temperature sensor, so the pins there will differ from the test frame. Any free pin will do.

### States

```
 power on -> STARTING -> READY <-> STOPPED
                           |  ^             |
                           v  |             v
                          FAULT          TESTING
```

- **Starting:** shorter than 5 s. The last card, its shots and all settings come back.
- **Ready:** every sound is judged.
- **Stopped:** everything is ignored until someone presses Start. Nothing heard while stopped is added later.
- **Testing:** the microphone page is in use. Sounds show up there and nowhere else: not on the card, not in the recordings, not in
  an app, and not as a fault. It ends in Stopped, by a button or by itself after 5 minutes.
- **Fault:** an output is high or keeps switching for more than 3 s without a pause, or one microphone stayed silent in three successive shots that the
  other three heard. The page names the microphone and its corner. The first clears itself when the output is quiet;
  the second clears at the next shot heard by all four, so measuring continues in this fault.

After a power cycle the target is Ready, not Stopped: "plug in and shoot" is what the housing design promises.

### Phone page

One page, made for a phone held upright, also usable on a tablet or laptop. It works without internet:
everything comes from the target.

```
+------------------------------+
| ● Ready         History  ⚙   |
|  [ ● Anna ]  [ ○ Ben ]       |   who is shooting: tap to switch
|        .-----------.         |
|      /   .-----.     \       |
|     |  /  (3)    \    |      |   card of the active shooter,
|     | |  (1) o    | |        |   numbered dots,
|     |  \    (2)  /    |      |   last shot highlighted
|      \   '-----'     /       |   pinch to zoom
|        '-----------'         |
|                              |
|  Last: 9                     |
|  Anna  27  (3 shots)         |
|  Ben   18  (2 shots)         |
|  3   9                       |
|  2   8   corrected           |
|  1  10                       |
| [ Stop ]      [ New card ]   |
+------------------------------+
```

- **Stop / Start**: one button. While stopped, the top of the page is red and says "Stopped: shots are ignored".
- **New card**: for the active shooter. Asks which card (the current one is preselected), then saves the old card in the history and starts an empty one. A card without shots is not saved.
- **A shot in the list** can be removed (for example a dry fire or a tap on the frame), with an undo.
  Numbers of the other shots do not change.
- A card holds at most 100 shots; then the target stops and the page asks for a new card. Without a limit a day of noise made the page unusable.
- **Card type** (asked by Jelle): the name of the card stands under it, as a button. It opens the list of cards, each with a small picture;
  one tap changes the type of the open card. The shots stay and are counted again. New card shows the same pictures.
- **Settings**: see below.
- A new shot appears within 1 s after impact. When the phone wakes up or reconnects, the page is correct again within 3 s, without a manual reload.
- Several phones may be connected; all show the same card. Two phones must work; more is a bonus.
- The target keeps the state; the phone draws the card and counts the points.

**Language:** all texts live in one file, with English and Dutch side by side. English is the default; the choice is
remembered per phone. The firmware sends codes, never sentences. A test fails if a text is missing in either language.

### Weapons and sessions

Asked by Jelle after using the page: the calibre belongs to the weapon, and every shooter has their own.

- **Weapon:** a name, a calibre (4.5, 5.5, 6.35 or another, 4 to 10 mm) and a type (break barrel, PCP, CO2, pump, other). One shared list, at most 20.
  The calibre counts in the score; the type is information only.
- Each shooter's open card has a weapon. Switching shooters switches the weapon along; for the card type see Shooters. Under the card stand both, each a button to change it at once.
- A finished card keeps a copy of its weapon, so changing or removing a weapon never changes an old score. A weapon with shots on an open card cannot be removed; the last one neither.
- **New session** is one screen: who takes part, each with a weapon and a card type, the shots per turn and the temperature. All is filled in as it was last time.
  Shooters and weapons can be added there. Begin moves every open card with shots to the history, gives everyone an empty card, and stops at
  "Hang up the card of ..." for the first shooter, because hanging up paper makes noise.
- Begin is all or nothing: when one card cannot be saved, nothing changes.
- Only those who take part stand above the card. Someone who comes later is ticked in Settings, Shooters, without ending the session.
- The button New session is offered when the target is stopped, when nobody has fired yet, and when the last shot is more than three hours old.
- Not chosen: only a weapon per shooter in Settings. Every shooting day would then start with a walk along the tabs.
- Targets from before this change: the old calibre setting becomes the first weapon, used by everyone.

### Two targets side by side

Asked by Jelle and his wife: they shoot next to each other and want both targets on one tablet, also in the field without WiFi.
First side by side; a match (start together, a winner) comes later on top of this. Approved by Jelle in the conversation, 29 December 2026.

**Approaches**

| | For | Against |
|---|---|---|
| **1. One target leads** (chosen) | Nothing extra to carry; every target keeps measuring and storing by itself | The picture is gone while the leader is off |
| 2. A travel router, or the hotspot of a phone | Technically the simplest | One more thing to bring and to power |
| 3. One computer for two frames | One ESP32 less | Long microphone cables; the targets no longer work apart |

The official firmware chains targets with a cable (token ring, one master) and leaves the thinking to a laptop. Ours think for themselves, so they only have to find each other.

- **Linking** is done once, on the second target: Settings, Target, Second target: the name and password of the first one. It restarts and joins the hotspot of the first,
  which is called the leader. The two need different names; the page proposes one. In a `--home` build both are on the home network and the second finds the first by its name.
- **The page** comes from the leader and talks to both targets directly. On a tablet the cards stand side by side; on a phone two buttons choose which one you see.
  Each target keeps its own shooters, weapons, card types and history. History, Settings and New session have a switch at the top: which target.
- **Only one listens** (idea of Jelle). Shots at the neighbour would otherwise make a target deaf for 0.8 to 1.9 s, and by calculation the bang of a rifle 8 m away looks like a
  hit near the centre. After each shot the turn goes to the other target, as soon as it has been quiet and at least 1.3 s later, so that people see the green. Shots per turn is a setting, 1 by default.
- A sound without a position ends the turn too: it was fired. Was it a door, then a tap gives the turn back.
- **Lights:** white: listening. Green: shot registered, until the turn has passed. Red: not listening, for whatever reason, so also after a sound without a position.
  Until the light ring is driven (stage 3) these colours are only on the page.
- **Red is not safe.** It says that this target does not listen, never that nobody shoots. "Stop both" on the page does not replace agreeing it with each other.

**Never two at once.** The second target reports to the leader four times a second, and the answer says whose turn it is, with a number that rises at every change.

- The second target listens only while the last answer that gave it the turn is less than 3 s old, counted from the moment it asked.
- The leader takes the turn back only when the second has said that it finished that turn or saw a later number, or after 5 s without a report.
- The second lost the leader: it is red, keeps its shots, and tries again. After 15 s it also opens its own hotspot, so it can be unlinked there.
- The leader lost the second: it can shoot on alone. If the second had the turn, a tap takes it back.
- A restart of either: the leader starts with the turn. Nothing about turns is written to flash.
- One second target at most; a third gets a refusal.
- Known limit: a leader that restarts during the turn of the second begins with the turn itself, so both may listen until the permission of the second ends, about 2 s.

The second target lets a page from the leader's address or from `target.local` read its answers, and no other page.

### Two targets, shooting at the same time

Asked by Jelle on 30 December 2026, approved in the conversation. In turns stays the default; **At the same time** is a setting of the leader (`TOGETHER`).

What makes it possible: 33 real pulse trains of our own hits were moved in time as if the pellet had struck a trap 0.3 to 3 m to the side. None was taken for a hit; all fell
outside the card. This is arithmetic, not a measurement outdoors. What makes it hard:

- **Deaf.** After every sound that is kept, a target is deaf for 0.8 to 1.9 s. With a shot every 20 s on both sides that would lose up to 1 shot in 10 (estimate).
- **The bang of a rifle.** By the same arithmetic a bang from 8 m, loud enough to be heard, looks like a hit near the centre. With real shots it stayed below the threshold, with little to spare.

**Approaches**

| | For | Against |
|---|---|---|
| 1. Throw away what comes from the side | Simple | Loses 1 in 10; cannot tell your own miss from a shot of the other |
| **2. The targets compare notes** (chosen) | Nothing of the proven measuring changes; about 1 in 40 lost (estimate, with a shot every 20 s) | Needs the connection |
| 3. Never deaf: keep recording while calculating | Loses almost nothing | The proven measuring part has to be rebuilt. Can still be done later |

- Both listen, so both are white. A hit makes only its own target green, for 1.3 s; it goes on listening meanwhile.
- Every target tells the other when it placed a sound, in the clock of the leader. The second works out the difference between the clocks from the question and the answer,
  and does not trust an answer that took longer than 60 ms. Two times within 60 ms are the same moment.
- **A sound without a position** waits up to 3 s, without writing to flash, so the target listens again after about 0.5 s (measured on the board: 0.23 s, plus 0.3 s of quiet). Did the other place a shot at that moment, then it was
  theirs and it disappears. Otherwise it goes on the card as "no position", as always: it can be your own miss.
- **Both placed a sound at the same moment:** probably a bang. Both shots become "uncertain" and do not count until someone says so.
- The magazine counts a late shot too. Before a new card, a new session or the removal of a shooter, everything that waits goes on the card.
- The second listens only while its permission of 3 s lasts, here too. So changing back to turns cannot leave two targets listening.
- The leader without the second goes on alone; every sound without a position then stays visible.
- Two shots within half a second of each other: the second one can be missed or lost with the first. Accepted. After a hit of its own a target is deaf for longer, as always: 0.5 to 1.9 s.
- "Stop both" stays, and still does not mean safe.

**To prove outdoors, possible with one board:** a second pellet trap 1 to 1.5 m to the side, ten shots into it. Does the target hear them, and does it call them outside?

### Shooters

- A list of names, kept on the target. Add, rename or remove them on the page. With one shooter only the name is shown (asked by Jelle after seeing the page); without a name, nothing.
- **Each shooter has their own card**, with its own shots, score and history. The page shows the card of the active shooter and the totals of all.
- **Switching** takes a tap on a name. The target goes to Stopped at once, because changing the paper makes noise, and the page says "Hang up Ben's card". Then:
  - Ben's card has no shots yet: one button, **Start**.
  - It has shots: **Continue this card** or **New card**. Both start measuring.
- **The next turn uses the same kind of card as the turn before** (asked by Jelle): an empty card takes over the type. A card with shots keeps its type, because another one
  would change its score. After New session with different cards for the shooters, everyone keeps the card chosen there.
- This works on every connected phone.
- Forgot to switch? Tap a shot in the list and choose who fired it. It moves to that shooter's card.
- **Magazine size**, off by default: after that many shots the target stops by itself and proposes the next shooter. Shots without a position count, because
  they were fired; removed shots do not. Shooters can be left out of the turn without removing them.
- Removing a name does not change old cards.

### History

- Finished cards stay on the target and can be opened on every phone: date and time, shooter, card, number of shots, score and the dots.
- **Save to phone** turns a card into a picture with the same information, so it can also be seen away from the target. The browser's own storage is
  not used as the only copy, because phones may clear it.
- Room for at least 500 cards. When it is full, the page asks to delete old ones; the target never does so by itself, and measuring continues.
- The target has no clock. It takes the date and time from the first phone that connects after switching on.

### Cards

Each card is one JSON file on the target. The same format has to carry stage 2, so it already allows several
targets; stage 1 only draws and scores rings.

```json
{
  "format": 1,
  "id": "rings-12-140",
  "name": { "en": "12 rings, 14 x 14", "nl": "12 ringen, 14 x 14" },
  "width": 140.5, "height": 140.8,
  "targets": [
    { "x": 1.25, "y": -0.4, "black": 21.4,
      "rings": [
        { "points": 1, "diameter": 105 },   { "points": 2, "diameter": 95.7 },
        { "points": 3, "diameter": 86.4 },  { "points": 4, "diameter": 77.1 },
        { "points": 5, "diameter": 67.8 },  { "points": 6, "diameter": 58.6 },
        { "points": 7, "diameter": 49.3 },  { "points": 8, "diameter": 40.0 },
        { "points": 9, "diameter": 30.7 },  { "points": 10, "diameter": 21.4 },
        { "points": 11, "diameter": 12.7 }, { "points": 12, "diameter": 4.4 } ] }
  ]
}
```

- Sizes in mm, positions from the centre of the card. `black` is the diameter of the black area.
- A shot belongs to the nearest target (as in the official firmware) but keeps its true place on the card.
- **Scoring:** a hit counts for the highest ring its edge touches: distance to the centre minus half the calibre
  is at most the radius of the ring. The calibre is that of the weapon (see below).
- **Figures** (stage 2) have one number of points each; see there.
- **Whole points only.** With a few mm of error, decimals would promise what is not measured. Near a line a shot can be one point off; the settings page says so.
- **The first card is the one Jelle shoots at**, shown above. Rings 1, 10 (the edge of the black), 11 and 12 were measured by Jelle; 2 to 9 are calculated, since a photo shows
  that rings 1 to 10 are evenly spaced. An official 10 m air-rifle card (ring 1 45.5 mm, 2.5 mm between rings, black 30.5 mm) is included as the second one.
- **The print is not always in the middle of the paper.** On Jelle's cards the centre is 71.5 mm from the left, 69 from the right, 70.8 from the top and 70 from the bottom.
  This may differ per supplier, so for a chosen card these four distances can be filled in on the page; that moves all its targets.

### Settings

| Setting | freETarget name | Default |
|---|---|---|
| Name of the target, also of the hotspot | `NAME_TEXT` | `TARGET` |
| Hotspot password; empty means open | `WIFI_PWD` | empty |
| Temperature in degrees C | `TEMPERATURE` | 20 |
| Correction right / up in mm | `X_OFFSET`, `Y_OFFSET` | 0 |
| *Frame:* microphone distance, depth, opening, corner order | `SENSOR`, `Z_OFFSET`, own, `MIC_ORDER` | test frame |
| *Frame:* measuring lines to the centre; front of each microphone to its line | own: `LINE`; `LINE_N`, `LINE_E`, `LINE_S`, `LINE_W` | 0: no lines, not measured |

Four tabs (asked by Jelle): **Shooters**, **Weapons**, **Card types** (every card with a picture, and where its print is on the paper) and
**Target** (once: microphones, align, frame, WiFi). The language is a button at the top. Temperature and shots per turn belong to the session.
The frame has a button for "test frame" and one for "box".

**Measured per microphone** (asked by Jelle). The legs of a bent KY-037 differ, so each microphone has its own distance from the centre. The frame gets a line per corner,
all equally far from the centre and farther out than the microphones; the distance of a microphone is `LINE` minus what was measured from its front. The numbers belong to
corners, not to inputs. A microphone that was not measured keeps half of `SENSOR`. The page refuses a distance more than 25 mm from that; an app can store settings one by one,
so the calculation also ignores such a value. Choosing another frame clears the five numbers, after a question. `X_OFFSET` and `Y_OFFSET` stay, with the advice to align again.
The box has no lines yet: its button will set `LINE` once they are drawn.

**Aligning.** The test frame showed a constant shift of about 1.7 mm to the right. The off-centre print explains 1.25 mm of it. To remove what is left: shoot at least five
shots, press Align, and drag all dots together until they cover the holes in your card. The page saves the shift.
Shots are stored without the correction, so it also applies to the card you are looking at.

**Microphone page.** Per corner: quiet or active now, number of pulses in the last shot, and how often it was the only one or the
missing one. A button "Test microphones" starts Testing: snap your fingers and see which corner reacts, without a computer.
It also offers a download of the last 50 recordings, in the format of the present test recordings, so a strange shot can be examined later.

### Network

- Hotspot `FET-<name>`, address `192.168.10.9`, page at `http://192.168.10.9`, and `http://target.local` where the phone supports it.
- Open by default, like the existing minimalist WiFi firmware. **Anyone in range can then operate the target.** The settings page says so next to the password field.
- No login page that pops up by itself: phones open it in a stripped-down browser that disconnects when closed.

**freETarget messages.** The same target can be used with existing apps, over TCP port `1090` and USB serial at 115200:

- `?` answers with one JSON object holding the settings, always including `NAME_ID`, `SENSOR`, `LED_BRIGHT` and `PAPER_TIME`. The desktop app recognises a target by these.
- `{"X_OFFSET":-1.7}` stores a setting; `ECHO` returns them. The password is never returned.
- `VERSION` answers with the firmware version. Unknown commands are ignored.
- Every counted hit is sent as `{"shot":1, "miss":0, "name":"TARGET", "time":3.21, "x":-4.25, "y":7.10}`; no position and uncertain hits are sent as `"miss":1`, because an app cannot show doubt.
- Shots are not sent again on reconnecting, because an app might count them twice.

Requirement: freETarget Minimalist for macOS, v0.3.11-beta.1 (`DaveStruve/freETarget-Minimalist-Desktop`), connects, reads the settings (it sends `?`) and shows five replayed shots in the right place.

### Storage

Settings, cards, shooters, the current card with its shots, the history and the last 50 recordings survive a power cut. A shot is saved during the
quiet time after its recording. From the start, the flash
is divided with room for two firmware versions, so updating over WiFi (stage 4) does not erase anyone's cards.

### Done when

1. All automatic tests pass: recordings, scoring at ring edges, totals per shooter, turns by magazine, card files, both languages.
2. The timing proof passes with two phones connected.
3. Without a laptop in the room: power on, join, choose the card, shoot 20 shots, stop, hang a new card, start, shoot again. Two shooters take turns with their own cards, and every finished card is in the history with the right shooter, date and score.
4. For those shots, after aligning: at least 18 of 20 within 3 mm of the hole, none marked as a normal hit while more than 6 mm off. Use fresh cards, at most ten shots each.
5. Pulling the plug halfway through a card loses no shot that was already on the page.
6. The page works on an iPhone and an Android phone.

## Later stages

### Stage 2: cards

**Step 1, ring cards by size (approved by Jelle, 28 December 2026).** Settings, Card types, Add a card: one screen with a picture that changes along.

- Filled in: name, width and height of the paper, number of targets (1 to 9), points and diameter of the outer and the inner ring, diameter of the black.
  Nothing is taken for granted: until a size is filled in, the picture uses an example, and saving asks for the missing ones.
- **Rings:** the rings between two measured ones are evenly spaced. Every ring in between can be filled in too; it then counts as measured and its neighbours follow.
- **Targets:** all targets of a card made here have the same rings. A choice of number gives a usual layout; each target is then dragged,
  or placed by the distance of its centre from the left and the top edge of the paper, which is what a ruler gives.
- The page warns when a ring lies outside the opening of the frame, because the target does not measure there. Saving stays possible.
- Own cards can be changed, removed, saved as a file and read from a file of someone else. The two cards of the firmware cannot be changed.
  A card with shots on an open card cannot be removed. A finished card keeps its own copy, so old scores never change.
- The target checks every card itself and stores only the known fields: at most 20 own cards, 20 targets, 20 rings, sizes up to 1000 mm. It gives the `id`: `own-1`, `own-2`, ...
- Own cards are not in the state but at `/api/cards`; the state has a number that changes with them.

**Steps 2 and 3, figures from a photo (approved by Jelle, 28 December 2026).** Built together, because figures need the photo.

- Settings, Card types, Add a card with figures. Fill in the size of the paper, choose or take a photo of an empty card, put four corners on the corners
  of the paper. The page straightens the photo, so sizes are right. The phone does the work.
- **A small copy of the straightened photo is kept with the card (asked by Jelle, 28 December 2026):** at most 640 pixels, about 50 kB. Every phone shows it, in
  the list of cards, while shooting and with old cards, with a thin line around what counts. It goes along in the file of the card.
  The target keeps 40 photos; the oldest one that no card uses makes room. An old card whose photo is gone shows its figures.
- **Tap a figure:** the page looks for print around the tap, against the colour of the paper, and draws its outline. Printed numbers and black edges belong to
  the figure, thin loose lines do not. Not good enough? Drag the points, add or remove one. Nothing found? Draw one from a simple shape.
- **Scoring:** every figure has its own points, as printed on the card. A shot whose edge touches a figure gets its points, beside all figures is 0.
  Touches it two: the highest. Only hit or miss: give every figure 1 point.
- Choosing, changing, removing, sharing and the warning about the opening work as for ring cards. Changing a card starts with its own photo.
- **A ring card can have such a photo underneath as well,** to see whether the rings that were filled in lie on the printed ones. That photo is not kept.
- In the card file a target has either `rings`, or `points` and `outline`: x and y of each point in turn, in mm from the place of the target.
  At most 20 targets on a card, and 32 points on an outline.

Five-target cards may not fit the
140 mm window and the 90 mm paper strip of the box; the page can warn, not solve it.

### Stage 3: the box

Behaviour is fixed in `design-box.md` of the housing project; the housing itself and its sizes are now in `design-compact.md`:

- Pins: motor 10 to 13, light 16, feed button 17, screen 8 (SDA) and 9 (SCL). Avoid 0, 3, 19, 20, 35 to 37, 43 to 46 and 48.
- White: ready. Green: shot registered, until the paper has moved. Red: starting, fault, or stopped on the page.
- White only while the target really listens. After a shot it is deaf for 0.8 s (at most 1.9 s measured), so green lasts at least that long.
  After a sound without a position: red until it listens again (decided by Jelle, 29 December 2026).
- Screen: WiFi name, address, ready or not, number of shots.
- 10 mm of paper is 752 motor steps in about 1.5 s (calculated, 24 teeth on the roller and 13 on the motor; the direction is not tried yet); coils off afterwards. Light limited to 1 A.
- No change of light, screen or motor between the first edge of a shot and the end of its recording. The target is deaf while the motor runs.

Paper movement is supported by card 4: where the paper was gone, positions were 3 to 6 mm off. Borrowed from the official firmware: move after every *n* shots.

### Stage 4: rebuilding

Install from a web page with one button (Chrome or Edge on a computer), update over WiFi with fallback to the previous version, join a home network
instead of the hotspot, guided microphone set-up including detection of swapped corners, and a build guide.

## Learned from the official firmware

Read in `ten-point-nine/freETarget`, `Software/ESP32`, version of 19 December 2026.

| Their solution | For us |
|---|---|
| Shot goes to the nearest target of a multi-target card | Used, on the page, stage 1 |
| Calibration shifts the centre of a group of shots onto the real holes | Used as Align, stage 1 |
| Reports a microphone that is active right after arming | Used as Fault, stage 1 |
| New visitors get all shots so far | Used on our page, stage 1 |
| Paper after every *n* shots, or only for shots in the black | First part used, stage 3 |
| Two firmware slots with fallback | Used, stage 4; flash divided for it in stage 1 |
| Two thresholds per microphone, to correct for a slowly rising sound | Same problem as our early microphone, but needs extra electronics. Ours is solved with the later pulses |
| Sensor for a pellet hitting the frame | Would catch our one false "good". Extra hardware; worth considering for the box |
| Direction-dependent correction from a scanned card | Not now: about 1 mm was left after a plain shift |
| Humidity in the speed of sound | Not needed: far below our measuring error |

Their calculation does not check whether the four microphones agree. Ours does, and that check is what rejects bad shots.

## Constraints

- MIT licence, as freETarget. Ideas are borrowed; if code is copied, its notice goes with it.
- Arduino core 4.0.0 for ESP32, built with `arduino-cli`, so others can use the ordinary Arduino IDE.
- The page uses no external files. Photos in stage 2 use an ordinary file field, because camera access from a page needs HTTPS.
- Branch `esp32-port`; code in `Software/ESP32/target`.

## Left to the builder

- Division into source files, as long as calculation and scoring stay testable on a computer.
- How the page receives updates, and which web server.
- How the state is stored, and how a half-written file is prevented.
- Exact look of the page, within the sketch above.

## Calls made by Claude

Jelle did not say these himself; they are listed so they can be corrected.

- Four stages, in this order.
- Polling on one core instead of hardware capture. This reverses what Claude said earlier.
- Whole points only.
- After a power cut the target is Ready, with the same card and shots.
- Hotspot open by default.
- Removing a single shot from the list.
- An uncertain hit does not count until someone taps it.
- A short pause in listening (at most 0.5 s) when something is changed on the page.
- Switching shooter stops the target until Start, Continue or New card is pressed.
- Stopping and proposing the next shooter after a magazine is available but off.
- History on the target, with a picture for the phone.
- English default, choice remembered per phone.
