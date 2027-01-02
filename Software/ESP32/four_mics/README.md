# four_mics

**Answer, 2 January 2027: yes.** The INMP441 is now the standard microphone of the [target firmware](../target/README.md), which does the same
arithmetic without a laptop. This program stays for experiments, and `waves.py` is the reference for the firmware. It also opens recordings that
were downloaded from the page of the target.

Can four INMP441 find the place of a shot? Records all four at the same time and works out the place in two ways, to compare
with the hole in the card. Wiring: [wiring.svg](wiring.svg) (in Dutch; the table below is the same).

| Microphone | Place | SCK | WS | SD | L/R | VDD | GND |
|---|---|---|---|---|---|---|---|
| 1 | north, top left | 15 | 16 | 17 | GND | 3V3 | GND |
| 2 | east, top right | 15 | 16 | 17 | 3V3 | 3V3 | GND |
| 3 | south, bottom right | 15 | 16 | 18 | GND | 3V3 | GND |
| 4 | west, bottom left | 15 | 16 | 18 | 3V3 | 3V3 | GND |

Never on 5 V. Seen from the front.

`./start.sh` puts the sketch on the board and opens the page at http://localhost:8766. It replaces the target firmware, not the cards
and settings on the board. The phone page does not work meanwhile. Every shot is kept in `sessions/`. To look at one again:
`uv run --with numpy python waves.py sessions/x.jsonl`.

1. The page shows the level of all four. "Geen signaal" means that a wire is wrong.
2. Tap next to each microphone: it has to be the first.
3. Fill in the distance from the centre to the sound hole of each, and the temperature.
4. Open http://localhost:8766/screen and press F11 or the green button: a large screen to read from where you shoot. It shows the
   number, whether the shot was heard and where it is; on a Mac a Dutch voice says it too (`waves.py ... --quiet` is silent).
5. Shoot when it says "Klaar voor het volgende schot". Number the holes on the card.
6. Press N for a fresh card. The shots of each card are numbered from 1, and the recordings keep the card and the number.

## The two ways

- **Threshold:** the moment the impact passes a tenth of its peak, worked out between two samples.
- **Slide:** the first half millisecond of one microphone is slid along that of another until they fit.

Root mean square error on simulated shots, ten places each. A real impact is less tidy:

| | Threshold | Slide |
|---|---|---|
| clean | 0.0 mm | 0.0 mm |
| noise, 40 dB under the impact | 0.4 mm | 0.1 mm |
| three times too loud for the microphone | 2.7 mm | 0.1 mm |
| every microphone hears another tone | 0.2 mm | 6.6 mm |

In the last case the four still agreed to 0.1 mm. So agreement does not prove that the place is right: only the hole does.

## The two pairs

One I2S input of the ESP32-S3 takes two microphones. The second input runs on the clock of the first, but may start a few samples
later, and one sample is 7 mm. So the board lets both listen to the wire of 1 and 2 for a moment, at the start and after every shot,
and compares. It says so when they slipped.

## The clock wires

SCK and WS go to all four microphones. At the normal output strength of the ESP32-S3 the edges were too slow for that: two of the four
gave noise. At the strongest (`GPIO_DRIVE_CAP_3`) all four were clean, with wires on a breadboard.

## State

Runs on a board with four INMP441 on the test frame (2 January 2027). In silence all four read the same within 1 dB, without false shots.

Fifteen taps with a pen on the card, compared with marks read from a photo: with the threshold the median error was 1.1 mm and eleven were
within 2 mm. Three were 2.9, 4.4 and 5.2 mm off; the pen ran dry around the last two, so those marks may be wrong. One tap failed: the pen
bounced and hit harder 10 ms later. Sliding did worse, with a median of 2.7 mm and 11.4 mm at most.

The same day in a shed, with pellets. They overload all four microphones, and some 5 ms of softer sound comes before the impact. The start is
still sharp: the wave goes down past half of the full scale. That rule was chosen on the first three shots and then tried on ten more.

Five shots on a fresh card, at least 2 cm apart, compared with the holes measured from the edges of the card in a photo: 2.3 to 2.9 mm off,
all the same way, because the card hangs 2.6 mm above the middle between the microphones. With that filled in as the middle of the card,
0.3 to 0.6 mm (each with the shift of the other four: 0.5 mm at most). The speed of sound was taken at 5 degrees; it was 4 in
the shed. At 20 degrees the error after the shift is 1.0 mm instead of 0.3 mm (root mean square), so fill in the temperature.

The fourth series, with the numbers written beside the holes and the same middle of the card: 0.8, 0.4, 2.9, 0.4 and 0.5 mm. The last two
holes were 3 mm apart. The one of 2.9 mm went 8 mm beside a fresh hole.

The fifth series, five shots spread out to 60 mm from the middle: 1.4, 0.8, 0.6 and 1.1 mm, and one that was 17 mm off. There the wave just
before the impact was loud at the nearest microphone and was taken for the start; the four disagreed by 2.5 mm, so it was orange. Now, when
the four disagree by more than 1.5 mm, each microphone in turn is put one wave later, and that counts only if it makes the four agree for
exactly one of them. That gives 1.6 mm, and the shot stays orange. It was made on this one shot; the 22 others never fit better that way.
Two shots without a pellet came to 112.3 and 114.5 dB at the softest microphone, and got no number.

The sixth series, six shots up to 60 mm from the middle: 1.3, 0.3, 0.2 and 0.2 mm, and one of 2.8 mm where the nearest microphone was again a
wave too early. Left alone that one had been 19 mm off, so the correction, made on the series before, also worked on a new shot. The other
one, a ricochet, gave a place beside the card and left only torn holes, some pushed through from behind: nothing to compare it with. It was red.

A sound that stays under 118 dB at one of the four is kept in `sessions/` but gets no number: 18 shots gave at least 119.1 dB everywhere,
hanging a card and writing on it at most 114.5. So start with `--taps` to try it with a pen. All shots were with one rifle and one kind of
card; a softer shot elsewhere could be passed over, and the screen counts what it left out.

Not solved: in the second series three shots landed close together in the black and one of the holes belongs to no measured place, so one
was some 8 mm off while the four agreed. The card may have been torn there already. The holes were not numbered.

Afterwards the one level became five, of which the middle is taken, because one fixed level had little room. That was done on these shots
too. The first, third, fourth, fifth and sixth series are in `tests/shots_20270102*.npz`.

While the calculation was moved into the firmware, the choice between the five levels became stricter: levels at which the four agree within
1.5 mm now go before levels at 4 mm. The ricochet sat on the edge of being "corrected" into a hit; now it is always red. The other shots stayed the same.

Tests: `uv run --with numpy python tests/test_waves.py` runs the real sketch on simulated sound.
