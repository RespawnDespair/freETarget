# Teaser: the INMP441 microphones

Portrait 4:5, 1080 x 1350, for Facebook. English voice-over (Jelle) with subtitles in the picture. Lines starting with `>` are spoken,
exactly as written. `I-N-M-P four-four-one` is shown as INMP441. Approved by Jelle on 2 January 2027.

Picture source: his own video of the fifth series of 2 January 2027 and the recording `20270102_163033.jsonl` of the same shots.

### 1. Hook
Picture: shot 1 with its real sound. Zoom on the card, then the screen turns green.

> That shot was found by four tiny microphones, at about four euros each. And this time, nobody had to touch a screwdriver.

### 2. What is new
Picture: shot 2 above; below it the output of the KY-037 (on or off) next to a real wave of the INMP441.

> Our acoustic target used the KY-037. It works, but it only says: loud, or not loud. And you have to tune every single one by hand.
> The I-N-M-P four-four-one is digital. It gives us the whole sound wave, forty-eight thousand samples per second. So the threshold is now just a number in software.

### 3. What is measured and calculated
Picture: shot 3 with its four real waves. Times: N 0, E 166, W 187, S 296 us. The lines cross on the card, the real hole fades in.

> Here is shot three. The pellet hits the paper, and the sound races to the four corners. Top left hears it first. Bottom right hears it last, three hundred microseconds later.
> One sample is seven millimetres of sound, so we calculate between the samples. We correct for the temperature, because sound is slower in a cold shed. Then we look for the one spot that fits all four times.
> The answer was just over half a millimetre from the real hole.

### 4. Not the speed of the firmware
Picture: shot 4. Text: "Math on a laptop, for data collection".

> By the way, the delay you see is not the speed of the target. In this test the ESP32 only records, and a laptop does the math. That way we keep every wave, and can improve the algorithm afterwards. The result now goes into the firmware.

### 5. The shot that went wrong
Picture: shot 5 turns orange. The dot jumps from the live answer to the hole. Then a shot without a pellet: the screen stays on 5.

> And that paid off right here. On shot five the microphones disagreed, so the screen turned orange. One of them had reacted to a sound just before the impact. We were seventeen millimetres off.
> We replayed the recording, and added a rule. Now it lands within two millimetres. On the next card, that same rule fixed a brand new shot.
> And a shot without a pellet? Ignored.

### 6. Comparison
Picture: the table, row by row.

> So, how do they compare? Accuracy is about the same, and that says a lot about the humble KY-037. The difference is everything around it: no tuning, far fewer corrections, and no false hits from a dry shot. For about two euros more per microphone. So the I-N-M-P four-four-one is our new standard, and the KY-037 stays as an option.

Prices: median of AliExpress listings for one piece on 2 January 2027, without shipping (11 of the INMP441, 9 of the KY-037).
Error: median distance to measured holes (20 and 19 shots), after taking off the fixed offset of the card.

### 7. Preview and credits
Picture: the compact box turns in the dark, the light around the card comes on. "Work in progress". Then the credits.

> And all of this is going into something a lot smaller. But that is for the next video.
> This project stands on the shoulders of freETarget, and the people who built the minimalist versions. Thank you, and see you at the next shot.
