# Explainer video: full script

Title: **Four $2 microphones, one ESP32: building a standalone air rifle target**

Landscape, 1920 x 1080, English voice-over and subtitles. Lines starting with `>` are spoken, exactly as
written; numbers are spelled out for the voice. Everything else is picture direction.

The video presents the project as finished (Jelle, 28 December 2026): no labels or remarks about what is or is not
tested or built yet. The story of the tests stays, with the real numbers.

## Part 1: how it works

### 1. Hook
Picture: a field, a black box, nobody near it. A shot. The card lights up green, a dot appears on a phone.

> This target has no camera. It has no laptop, and it needs no internet. It knows where you hit because it hears it.
> Four microphones that cost about two dollars each, and one ESP32. Here is how that works, what went wrong, and what we built with it.

### 2. Sound as a ruler
Picture: front view of the test frame, a pellet goes through the card, a ring expands to the four corners. A counter runs in microseconds.

> When a pellet punches through paper, it makes a short, sharp crack. That sound spreads out in every direction at the same speed.
> On the cold morning we tested, that was about three hundred and thirty-five metres per second. In other words: one millimetre takes three microseconds.
> There is a microphone in each corner. The one closest to the hole hears the crack first, and the farthest one hears it last. We never need to know when the shot was fired. The differences are enough.

### 3. From time to position
Picture: real shot 1. Times appear per corner: W 0, N 14.4, S 57.2, E 73.2 us. Three curves are drawn and cross at (-13.8, -3.6) mm. Then the search: the card stays in view, every point shows its error, the best one wins; the first rounds are slow, the rest run faster with a magnifier for the last millimetres.

> This is a real shot. The bottom left microphone fired first. Top left followed fourteen microseconds later, bottom right after fifty-seven, and top right after seventy-three.
> Each difference between two microphones puts the hole somewhere on a curve, a hyperbola. Where the curves cross, that is your hit.
> Real measurements never cross in one perfect point, so we look for the best fit. Start in the centre, and try the eight positions around it. For each one, ask: how far off are the four times? If none of them beats the spot we are on, we halve the step, and the net gets finer. If one does, we move there, and look around again. It starts at sixty-four millimetres, and stops below a hundredth.
> The answer: almost fourteen millimetres left, and three and a half low.

### 4. The cheap microphone
Picture: KY-037 close-up, the capsule, potentiometer and LM393 named. Below it a digital trace that turns into a dense comb at the threshold.

> The microphone is a KY-037, a hobby module you find in many sensor kits. It does not give us a waveform. A comparator on the board only says: louder than the threshold, or not.
> And it is messy. The comparator has no hysteresis, so around the threshold its output chatters, at more than a million switches per second. We need the very first edge, and it is followed by a storm.

### 5. Catching the edge on the ESP32
Picture: the ESP32-S3 with its two cores. Core 1: a tight loop, the four pins read as one 4-bit value. Core 0: Wi-Fi, web page, storage. Then the timeline: 20 ms slices, first edge, 100 ms recording, 300 ms of quiet. Code on screen: `(REG_READ(GPIO_IN_REG) >> FIRST_PIN) & PIN_MASK`. 

> The obvious solution is hardware capture, and the ESP32 has it. We tried it. The timing was perfect, but the chatter overwrote the captured time before the interrupt could read it. We lost edges.
> So we did something that sounds worse, and works better. One of the two cores does nothing but look. It switches its interrupts off, and reads all four pins in a single register read. One read, one clock, so the four channels can never drift apart.
> Every sample is timed with the processor's own cycle counter. While waiting, it looks in slices of twenty milliseconds, so the watchdog stays happy. After the first edge, it records every change for a tenth of a second.
> To tame the chatter, an output counts as active until it has been quiet for twenty microseconds. That cleans up the end of each pulse, and never delays the start. Then it waits for three hundred milliseconds of silence, and it is ready again.
> The other core is free for everything else: Wi-Fi, the web page, and storage.

### 6. The free lie detector
Picture: four times become three differences; two are used for x and y, the third turns into a gauge "residual". Below 1.5 mm green, up to 4 mm amber, above that red.

> Four microphones give three time differences. A position on a card only needs two. That leaves one spare, and it may be the most useful number in the whole project.
> If all four microphones agree, the leftover error is a fraction of a millimetre. If one of them is wrong, the error jumps. Up to one and a half millimetres, we trust the shot. Above that, something is off, and the target should say so instead of showing you a confident wrong answer.

### 7. Repairing a bad shot
Picture: real shot 7. Red dot at (-63.6, 63.2), residual 10.6 mm. The first pulse of N is crossed out, a later one 235 us further on lights up. The dot jumps to (-31.5, 31.2), residual 0.2 mm. The measured hole at (-33.4, 30.8) fades in.

> Here is one that went wrong. The calculated position is far off, and the error is more than ten millimetres. Three microphones agree, but the top left one fired two hundred and thirty-five microseconds too early.
> But we recorded everything, not just the first edge. So we can ask: what if one of its later pulses was the real one? Try them, and a single answer fits. The error drops to a fifth of a millimetre, and the dot lands two millimetres from the actual hole.
> We designed this repair on shots like this one. Then it fixed two new shots live, on the next card. And if two different answers fit, the target does not guess.

### 8. What the tests really showed
Picture: photo of a card from 27 December, all dots red. Then the four cards of 28 December; end on card 4 with the calculated circles over the holes. Small text: "Cards 1 to 3, recalculated with the latest software".

> It did not start like this. On the first day we recorded twenty-one shots, and not one of them was right. The microphones were far too sensitive, so they reacted to other sounds before the pellet.
> The fix was a small screwdriver. On the second day we fired thirty-three pellets, and no microphone missed a single one. On the first three cards, twenty of the twenty-two positions are within about three millimetres, recalculated with the latest software.
> Of the other two, one was correctly rejected. The other went through the plastic edge of the card holder and was wrongly called good. This is not competition scoring. But for a fun afternoon of shooting, it is very usable.
> In these first tests, a laptop did the math. Now, that math runs on the ESP32 itself. We played all fifty-six recordings back to it, and every one came out right: the right outcome, in the right place.

## Part 2: the target

### 9. One box
Picture: `concept_iso.png` geometry turning, then transparent. Parts light up from front to back: ring, card, paper strip, microphones, steel trap, electronics.

> And that is what makes this possible: a target without a laptop. Everything you have seen so far fits in here.
> One black box, thirty centimetres wide and forty-one high, that you carry with two hands. At the front, a ring that holds your card. Behind the card, a strip of fresh paper. Then the four microphones, aimed at the centre. Behind them, a steel trap that catches the pellets. And on the back door, shielded by that steel, the electronics.

### 10. Put it in a field
Picture: the box is set down, a USB-C cable runs sideways to a power bank well out of the line of fire. A backstop stands behind the box. The light goes from red to white.

> Put it down, plug in USB-C, and shoot. It runs on five volts, so a three amp power bank is all you need. No wall socket, no network, no router. Just keep it dry, because it is not made for rain.
> One serious note. The box only catches what goes through the window. A miss goes straight through the wood. So always use a proper backstop behind it, and keep the power bank well out of the line of fire.

### 11. Its own access point
Picture: the small screen on the back shows FET-TARGET and 192.168.10.9. A phone and a tablet join and show the same card.

> The target makes its own Wi-Fi network. A small screen on the back shows its name and address. Join it with your phone or tablet, open the page in your browser, and you are in. There is no app to install and no account.
> Several devices can watch the same target. And if your phone falls asleep, nothing is lost, because the target remembers every shot.

### 12. The page
Picture: the real phone page (`Software/ESP32/target/web`), with simulated shots. Dots appear one by one. Tap "Ben": "Hang up Ben's card", Stopped, then Start. Then History, a card, Save to phone. A hollow dot with "?" is tapped and counts.

> A shot appears within a second, with its number and its score. Not sure about a shot? Then you get a hollow dot with a question mark. It only counts if you say so.
> Shooting with friends? Every shooter gets their own card. Tap a name, and the target stops listening while you hang up the next card. Press start, and carry on. It can also stop by itself when the magazine is empty, and suggest who is next.
> Finished cards go into the history, with date, shooter and score, and you can save any card to your phone as a picture. The page speaks English and Dutch.

### 13. The light
Picture: `concept_light.png`: white, green, red, seen from the shooting position.

> The light around the card tells you what is going on, even from ten metres away. White: ready. Green: your shot was registered. Red: do not shoot, because it is starting up, something is wrong, or someone pressed stop.
> But it only tells you about the target. It never tells you that the range is safe. That is still your job.

### 14. Paper and pellets
Picture: side view, the strip advances 10 mm after a shot. Then: ring off, card swapped, ring on. Back door open, sled out, pellets emptied.

> Remember that crack? It needs intact paper. In our tests, accuracy dropped once the middle of the card was shot away. So a small stepper motor pulls fresh paper behind the card, one centimetre at a time.
> The ring is held by magnets, so changing a card takes no tools. The trap slides out of the back on a sled, so you can empty the pellets. And every part can be replaced on its own.

### 15. Make it yours
Picture: four tiles appear one after the other: own card from a photo, silhouettes and several targets, build your own, existing apps.

> And you are not tied to one kind of card. Take a photo of your own, mark the rings, and shoot at it. Or shoot at silhouettes, and at cards with several targets.
> You can build one yourself: install it from your browser, update it over Wi-Fi, and follow the build guide. And it speaks the freETarget messages, so existing apps can connect to it.

### 16. Closing
Picture: back to the field, evening light. Three lines: listen carefully, check the answer, never guess. Credits: freETarget by ten-point-nine; the minimalist version by stoeckli; freETarget Minimalist by Dave Struve.

> So that is the whole trick. Listen carefully, check the answer, and never guess.
> This project stands on the shoulders of freETarget and the people who built the minimalist versions. Thank you. If you want to build one yourself, the link is below.
> Four microphones, one chip, and a field. See you at the next shot.
