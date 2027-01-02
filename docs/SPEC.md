# ST Guitar: what it is and how it is built

A guitar amp plug-in of the ST family: pedals on a board, an amp head, its cab with two microphones, an EQ and a rack of effects,
each in its own view. Design approved by David on 2026-12-20: `docs/design/1A` to `1G` (2000 x 1273 px). The window is
1100 x 700 like ST AG: **1 picture pixel = 0.55 window pixels**. The pictures were drawn from the sources in `docs/design/mockup`
(run `node gtr/one13.mjs` there); their numbers are in a 1600 x 1018 frame: **1 mockup unit = 0.6875 window pixels**. Where
the text and a picture disagree, the picture wins; where a picture and its source disagree, the picture wins.

Never mention other companies, their products, presets or artwork: not in code, comments, docs, tests, names or commit messages.
Amps, cabs and pedals have our own names; microphones are called by type and number only (`micName`, as in ST AG).

## What is built
Only these, even where a picture shows more:
- Pedals: the green **Drive** (a mid-hump overdrive), **Growl** (low dirt under the guitar), **Chug** (takes the boom out of each
  pick), **Transpose** (the whole guitar up or down), **Thicken** (the octave below), **Bend** (a pitch treadle), **Squeeze**
  (a fast compressor), **Ember** (a soft, wide overdrive with little gain) and **Swirl** (a phaser: one knob, and Edge). The Add
  pedal place offers the ones not on the board (the pitch pedals first, then Squeeze, Swirl and the dirt) and puts the chosen one at
  the end of the chain.
- Amps: **Tight**, a red high-gain head, **Reaper**, a dark green modern one, **Chime**, a copper one that rings and breaks up early,
  **Glass**, an ice-blue clean one with springs and a tremolo, and **Storm**, a violet one that crunches and barks, between Chime and Tight. The row of amps in 1B has become the dock (see the Amp view).
- Cabs, one for each amp, in its colour: **4x12 Modern** (Tight; a large closed-back straight 4x12), **4x12 Reaper** (a compact
  closed 4x12: a tighter low end, a darker top), **2x12 Chime** (open back, two light speakers: little thump, a tall bright double
  peak), **2x12 Glass** (open back, two heavy speakers: firmer lows, smooth highs) and **4x12 Storm** (a closed straight 4x12 with four
  light speakers of the old kind: a round thump, warm low mids, a bark near 1.4 kHz, a gentle top). Any amp plays through any cab, each side
  through its own; or per side an impulse response from a file instead. Of the four places a mic can be set to, a 2x12's two
  speakers are one per column and row (`cabPlace`); which of the column's two it is belongs to its sound, not to the drawing.
- Microphones: Dynamic 57, Ribbon 121, Dynamic 421, Large 87, Small 84.
- EQ: ST EQ's engine and display, drawn like the rest of the window.
- Rack: Compressor, **Chorus** (Classic, Ensemble, Wide), **Delay** (Clean, Tape, Analog, Smear, Reverse) and **Reverb** (Room, Hall,
  Plate, Cloud, Spring, Shimmer). Delay and Reverb can duck: they step back while the guitar plays and swell up in the gaps.
- Global: Input (with the side the guitar is on, and Set Input Level), Gate, Doubler, Output, the meters, Bypass, Tuner, oversampling.

## Rules that hold everywhere
- Read `../st-shell/CLAUDE.md`, and for anything on screen `../st-shell/docs/DESIGN.md` ("Silk style") and `docs/COMPONENTS.md`
  there. ST Guitar builds against the shell's main.
- Colours live in `Source/ui/Style.*` only, by what they are for (no hex anywhere else):

  | For | Colour |
  |---|---|
  | lines | `#bdbac6` with per-line opacity; on a device mixed 30 % toward its colour (`style::rest`) |
  | the Tight amp and its 4x12 Modern cab, the EQ and the global controls | red `#f2605d` |
  | the notch's icons | white (faded while their section is off) |
  | the Reaper amp and its cab | dark green `#1f9a5e`, its covering `#0b1c14` (`style::ampFace`) |
  | the Chime, Glass and Storm amps, each with its cab | copper `#dc8c5e`, ice blue `#a6dcf0`, violet `#c07bff`, each with its own covering (`style::ampFace`) |
  | Drive | green `#4fca7f` |
  | Growl, Chug, Transpose, Thicken, Bend, Squeeze, Ember | yellow `#e9c84a`, teal `#3fc6c4`, pink `#f07ab2`, periwinkle `#8593f7`, lime `#aad651`, cream `#e0cfa8`, ember `#ff7f3f` |
  | Swirl, Chorus | orchid `#d884f2`, mint `#52d3b4` |
  | Compressor | orange `#f3a14b` |
  | Delay | blue `#62a6f5` |
  | Reverb | purple `#a873f2` |
  | pedal board, rack rails, a side that is off, an impulse-response cab | grey (lines only, no glow) |
  | a mic panel | the colour of the cab on its side |
- Gestures of the family on every control: drag (the pointer is hidden and comes back), Shift = fine, double-click types a value,
  Cmd-click (Ctrl on Windows) or Alt-click resets, wheel nudges, right-click menu. How far and how fast is the shell's (`st::feel`);
  what lies under the pointer (the EQ's handles, a mic on the cab, the gate's line, Bend's treadle) goes with it, 1:1.
  Every control has a tooltip and a name for screen readers. Menus with `st::showMenu`. See "Controls, keys and undo".
- Nothing pops: things ease with the frame's `dt` (`st::FrameClock`). Repaint only what changed, and nothing at rest: once the sound
  has died away and the displays have scrolled empty, no view and no open panel draws. A frame of the whole window stays under
  10 ms at 2x.
- Audio thread: no allocation, locks, logging or files. Chunks of at most 64 samples, always two channels (mono input is copied).
  Anything that glides is smoothed. Works at 44.1 to 192 kHz with the same sound.
- A part that is off gives back its input bit for bit (after a short fade) and costs next to nothing. While both channels are the
  same, a part works out one and copies it (`circuit::Twins`).
- Parameter IDs, ranges and the order of choices are permanent once on main (`tests/FrozenParameters.h` only ever grows). A list that
  may still grow is a `GrowingChoice`: 16 steps for the host, new entries at the end. So are the public interfaces in
  `Source/dsp/*.h`.
- Between the threads only atomics and mailboxes. Lock order: the host's callback lock, then `configLock`, never the other way round.

## Sound
Signal flow (`dsp/Engine.*`): **Input side -> Input gain -> Gate -> Doubler (makes the second take) -> pedals in board order -> amp
-> cab (two mics) -> Doubler (places the takes left and right) -> room -> EQ -> rack units in rack order -> Output gain**. While the
Doubler is on, each channel of the pedals, the amp and the cab is a take of its own. The tuner listens after the input gain. The
pedals and the amp run oversampled (Oversampling in the footer: 1x (default), 2x, 4x). The latency shown in the footer is what the
plug-in reports. A DI guitar peaks around -12 to -6 dBFS; at the default settings the output is about as loud as the input. The
standalone app alone has a ceiling after Output (`Ceiling`): one gain for both sides keeps the peaks at -0.3 dBFS, bit for bit
nothing while nothing goes over. In a host the output is never limited.

| Part | Made from | Notes |
|---|---|---|
| Input side | new (`dsp/Channels.*`) | which side of a stereo input the guitar is on. Left or Right plays that side on both, Stereo both as they come. Auto: the louder side on both once the other has been 30 dB under it for a second of playing, stereo again as soon as it comes within 20 dB; after a reset the first note decides in its first 5 ms, and until then the louder side plays on both from the moment the other is 20 dB under it. The same on both sides passes bit for bit. Bypass passes what the host sent. |
| Gate | ST DN's `Denoiser` | before the pedals, keyed on the input: a full-band expander and five high shelves (250 Hz .. 6 kHz) in series, each with its own detector, so a ringing note keeps the range it needs while the hiss above it goes down; a pick opens all at once. A dying chord fades once: a stage that has begun to shut only shuts further (at most 50 dB a second) until a new note (3 dB over the last 200 ms) or a level 4 dB over its threshold; a hand on the strings shuts it at the Release. The noise's shape is learned from what stands still for a second in every band, up to 12 dB over the threshold, and kept with the session, for each side of a stereo guitar; the threshold then works at least 7 dB over that noise (lifted by 12 dB at most). Threshold, Strength (100 %: shuts fully, -66 dB and more), Release, Delta = hear what is taken away. Zero latency. |
| Doubler | new (`dsp/Doubler.*`) | the same part played twice. In front of the pedals a second take is made from the clean guitar; each take has its own pedals, amp and cab, and an ear only ever hears one of them. Every pick draws anew: the distance (Time on average, 0.45 to 2.2 times that at Loose 50 %, 1.8 ms at least), the tuning (a spread of 3 cents), the phases between strings and partials (three allpasses, 90 Hz to 1.5 kHz, in front of the amp, which then distorts another wave), level and tone (about 1 dB). The first take is the guitar as it was played, never late; so that it does not always lead, the two change sides between picks, never more than three notes in a row with the same side first. Below 120 Hz only the first take plays, on both sides. A held note stays within its limits and does not swim. Width: 100 % = one take a side, 0 % = both in the middle; turned down, or in mono, a clean sound can shimmer like a chorus. As loud as the guitar alone, about 3 dB less in mono, as any two takes. The input's middle is what is doubled. The switch fades over 20 ms; it costs a second amp while on, nothing while off. Its random numbers start again with every reset, so a bounce repeats. |
| Growl | new | boosted 24 dB (the lows up to 20 dB more), clipped hard at full scale with its aliasing taken out, mixed with the guitar as it came in; Growl = how much, Level = the pedal's volume (5 = as it is) |
| Chug | new | split at Freq (12 dB/oct each side); a pick turns the lower half down at once, it comes back along an S-curve; Chug sets how long that takes, up to about a quarter of a second. Follows the picking, not the level. |
| Transpose, Bend, Thicken | new, one shared `Shifter` | a tap reads a short delay line at another speed and jumps to a place where the wave looks the same (correlation over 28 ms, one period or a chord's common one, at most 75 ms back), crossfaded. A pick pulls the tap to it, and a hand on the strings pulls it to the present. No latency reported: attacks 1 to 2 ms late when shifting down, about 4 ms when shifting up (medians). Both channels share one tap, so a stereo picture stays; the Doubler's two takes have one each and stay as far apart as Time says. 0 semitones = bit for bit the input. Bend's treadle sweeps from the guitar's own pitch to Range. Thicken mixes the octave below, low-passed at High Cut, at equal power. `PickDetector` and the windowed sinc between the samples (`dsp/TapTools.*`) are shared with the Doubler. |
| Squeeze | new | a fast compressor whose detector listens to what it has already turned down: threshold -20 dBFS (a little higher at firmer ratios), 4:1 to 20:1 with a soft knee, Attack 0.02 to 0.8 ms, Release 50 to 1100 ms and up to 0.3 s longer after a long squeeze. Input drives the guitar into it, Output sets the level after it (4 dB a step), Dry mixes the untouched guitar back under it. The further it is down the more second harmonic it adds. Both channels go down together; the Doubler's two takes each by themselves. Its lights show 1 to 20 dB. |
| Drive | new | the circuit itself, solved per sample: the gain loop with its diodes, its small cap and the Drive pot in one equation (only the mids above ~720 Hz drive the clipping, the clean signal is added back), then the exact tone stage, level. Level at noon is about unity at Drive 0. |
| Ember | new (`dsp/SoftDrive.*`) | the circuit itself: a first amplifier that lifts the top, the Gain pot on both sides of it (more feedback here, less resistance in front of the next), a second one with 220k beside 6.8k and two pairs of diodes in its feedback, so it bends softly and goes on growing when the strings are hit harder; then its Tone network and Volume. No hump: at Gain 7 5 kHz stands 5 dB higher against 1 kHz than in the Drive, 100 Hz 1.5 dB. Clean at Gain 4 when played softly (330 Hz: harmonics 76 dB down at -40 dBFS, 30 dB at -20, 18 dB at -6). Volume 5 is about unity at the default Gain, 10 is 15 dB more, to push the amp. Before the Drive in the signal. Follows the parts' equations within 0.5 dB; its curves are antialiased, 176 kHz or more inside. |
| Swirl | new (`dsp/Phaser.*`) | a phaser solved as its circuit, in volts: four stages whose corners four transistors move together, mixed with the guitar, so that two holes (0.41 and 2.41 times the corner) sweep up and down. The sweep is a cap charged and discharged through Speed, one turn in 7.6 s to 0.1 s, rounder and narrower the faster it goes. Edge leads the last stage back to the second, solved without a sample of delay: a hump between the holes; behind a pedal turned right up it gives way, so the note never falls into the octave below. As loud on as off. |
| Tight (amp) | new | high input (Lo = -6 dB); five tube stages, each with its coupling cap, the low-pass its grid makes, a plate that gives way gently first and swings further one way than the other, a cap that charges when the grid conducts and (from the second on) a cathode that follows the current. Gain with its caps stands after the first, the passive bass/mid/treble stack (with what drives it and what hangs on it) after the last. Power amp: the tubes in a feedback loop solved without a delay, which carries the cab's resonance near 100 Hz, Presence (less feedback in the highs) and Resonance (less in the lows), then the most they can swing, with a high-pass in front of it and one behind. Bright is the amp's other voice, with parts of its own throughout: open to the top, scooped in the low mids; as loud at the default Master, louder above it. Crunch = the third and fourth stage left out, with either voice (looser, less gain, clean at Gain 0, dirtier with every step; with Bright tighter and brighter). Without Bright, Gain does most of its work up to 4: clean at 0, saturated from 3, from 5 up more sustain and low end at the same level. Low, Resonance and Presence, and Mid without Bright, go on where the circuit alone would do little: Low, Mid and Resonance above 5, Presence below 5. Master falls evenly to silence (-5 dB at 3, -21 dB at 1 without Bright). Bright and Crunch crossfade: the other path runs in unheard for 40 ms, then they change over in 20 ms. Gain and Master changed together, as by a preset, wait for each other: no burst. It has a lot of gain, so it wants the gate: a hiss of -92 dBFS comes out about 27 dB under the guitar at the defaults, 6 dB under it with Bright at Gain 10. Runs at 176 kHz or more inside, its curves antialiased (Bright's middle stages, and the last one with Crunch, in half steps); what that takes off the top is put back, so all rates sound alike within 0.2 dB. Power off: the amp is left out, the guitar goes straight on to the cab. Standby: the amp is silent (fade), the lamps dim. |
| Reaper (amp) | new (`dsp/Reaper.*`) | tight and very saturated, about equally loud from Drive 4 up (from there on it is dirt, then sustain): a gentle clip, a filter (lows out, mids up), Drive (0 to 73 dB, 63.6 at the default; more would mostly lift the noise), a soft-kneed clip, a voicing filter that puts the weight back, a three-band leveller (splits at 69 Hz and 2.19 kHz; lifts what is quiet, holds what is loud), a last filter. Then the tone knobs, 5 = flat: Low, Mid and High are bells at 50 Hz, 666 Hz and 4.18 kHz, Presence a high shelf at 7.8 kHz, 12 dB either way; Volume is 6 dB a step (5 = as loud as Tight). Runs at 176 kHz or more inside, its clips antialiased. Power and Standby as Tight. `Amps` runs the head that is chosen; changing it crossfades (12 ms). |
| Chime (amp) | new (`dsp/Chime.*`) | the circuit in volts: two channels played together, Normal (one stage and its volume) and Brilliant (a stage, a small coupling cap that keeps the lows back, a volume with a bright cap, a second stage with a follower, then the network of Low and High). Each drives one grid of a long-tailed splitter, both the same way up, so they add. Driven far, the splitter's first plate rises again and both sides of the power amp pull, which is what Normal does near 10. Cut takes the top off between the splitter's plates, solved as one network with the coupling caps, which charge when the power tubes' grids conduct. Four power tubes that bias themselves, with no feedback around them, so they break up early and softly; their plates give way at the end of their swing, and the speaker's impedance is heard in full. Low and High take the mids with them. Low above 5, High below 5 and Cut below 5 go on with a gentle shelf where the network has little left to give. Volume comes after everything, 6 dB a step (5 = about as loud as Tight). Runs at 176 kHz or more inside, with the top evened out between the rates; what is driven hardest is antialiased over two samples. |
| Glass (amp) | new (`dsp/Glass.*`, `dsp/Spring.*`) | a stage that clips only when it is hit hard and drifts a little when it is; Low, Mid and High, the passive network with the source and the load it really has, its pots' tracks bent at 5 (Mid lifts the top a little with the mids; above 7.5, where the network has no more lows to give, Low goes on with a lift of its own, 4 dB at 10); Gain with its Bright cap, on a track that is quick up to 2 and even from there; a second stage that gives first, softly to one side and at once to the other; the springs' return, the tremolo; and a power amp without a loop: the tubes' rounding, the transformer's bottom end, the speaker's pull at 118 Hz, and the plates' limit across the speaker, so that its resonance is held with them and doesn't ring on behind a clipped sound. Clean until about -20 dBFS at Gain 4. The same sound at every rate: what the antialiased curves take off the top is made up for at the end. Reverb: four springs of dispersive delays that fall 60 dB in about two seconds; their driver listens at the second stage's grid, so what the clipping takes off the dry sound they still get. Tremolo: a lamp and a light cell (Speed 2.4 to 9.6 Hz, down fast and back slowly), off at Depth 0. Volume as Chime's. |
| Storm (amp) | new (`dsp/Brit.*`) | the circuit in volts: Input High goes through one more stage than Low (34 dB more gain), a stage that leaves the lows behind; then Gain with its two treble caps, bright when it is low and flat when it is up; a cold second stage; a third stage and a follower, where most of the crunch is made; Low, Mid and High (the network solved exactly, with Master as its load, the knobs taking from each other as there); Master; the splitter, whose grid draws current when Master is far up, so that the wave moves off its middle; and four power tubes that clip hard in a strong feedback loop, solved within each sample; Presence takes feedback away in the highs. Just breaking up at Gain 2 (440 Hz: harmonics 29 dB down at -30 dBFS), a crunch by 3, a wall from 6 on (11 dB down at -40 dBFS, 3 dB down at -14 dBFS). Up to about Master 3 it is a volume, above that the power tubes give weight and edge more than level. Where the circuit leaves a knob little to do, it goes on behind the power amp: Low, Mid and High above 5, Presence below 5 and a little above. Nothing in it sags. Curves average neighbouring samples against aliasing, and the treble this takes is given back, so it sounds the same at every rate. The chain is worked out in four pieces side by side, three inner samples late. Runs at 176 kHz or more inside. |
| Cab and mics | new, on ST AG's `MicDesigner` / `MicConvolver` approach | each side designs one impulse response on a worker thread from cab + speaker + mic + position + distance: a magnitude curve on a log grid (five boxes, each with its thump, its box modes, its speakers' peaks and dips, a steep edge near 5 kHz, and narrow cone modes that differ per speaker; mic response; cap = brighter, cone edge = darker; close = proximity bass for directional mics, far = less bass, more early reflections; the neighbouring speakers and the edge of the baffle arrive a little later). With both mics at their defaults every cab is balanced as a whole: full and even from 120 Hz to 4 kHz (more body than bite), steep on both sides; what sets the five apart, half an octave wide and less, lies on top (any two are 1.5 dB rms or more apart). Every head is as loud on each of them (within 0.6 dB, `CabDesign::evenDb`). One phase for all: **whatever the mics, their places and distances, both sides are in phase.** The direct sound of every design starts at the same moment (0.3 ms, as if every mic were 10 cm away; not reported as latency) and the same way round; in the mids and highs all mics share one phase curve, in the lows they come close to it. Distance changes the tone and the reflections, never the time. Phase is a deliberate flip by hand, off in the defaults and in every preset; what was saved before the mics were lined up (no `MICS` child in the state) starts with it off. The cab knows nothing of the head in front of it: an amp and a cab that are each right need no curve between them, and the EQ starts flat. The later cabs' lows are lined up with the first cab's too, so two sides with different cabs add up (the worst pair of settings loses 2.7 dB in one third of an octave); that costs the open cabs some accuracy in their lowest octaves: with a mic far away they keep more lows than drawn. A 2x12 has two speakers on a diagonal (Chime upper left and lower right, Glass lower left and upper right); a mic set to an empty place stands at the speaker in the same column (`cabPlace`). Zero-latency convolution, crossfaded on change. An impulse-response file replaces cab + mic of its side (`CabFile`: wav/aiff of up to 32 bits and 30 s, 8 to 768 kHz, resampled, lined up with the other side: silence in front goes, reversed polarity is turned round, a linear-phase file becomes minimum phase; the second from 10 ms before its sound; stereo is mixed, or the louder channel alone when the two cancel; kept in the state so a session opens without the file). A file that can't be used changes nothing and says why. The convolution runs its first samples as a plain filter, then small and large partitions, the two sides' large ones half a block apart. The Doubler's takes go through on their own, both mics in the middle of each, as loud as they are together where they are panned. |
| Room | shell `Reverb`, small room | fed by each mic's room send (Off at the left end), returned in stereo |
| EQ | ST AG's port of ST EQ's `Engine` in zero latency (`Source/dsp/Eq*` there) | 8 bands, dynamics, depth, stereo placement; no profile layer. Spectral bands work in overlapping frames (`SpectralFrames`), 2048 samples at 44.1 / 48 kHz and the same time at higher rates, where a frame is done in pieces of 32 samples, which adds 320 samples of latency |
| Compressor | ST AG's `Dynamics` (from ST Vox's compressor), one style | threshold, ratio, attack, release, makeup, mix; gain reduction for the meter. Switched on in the middle of a note it takes at once what it would have taken by then; after a start or a reset the first note gets the attack like any other |
| Chorus | new (`dsp/RackChorus.cpp`) | short delay lines that sway, read through six points. Classic: one voice a side, against each other. Ensemble: three voices a third of a turn apart with a quick shimmer on top. Wide: two voices that hardly move, each taking away some of the other side, beside a guitar that stays whole (7 dB less of it over the Doubler's two takes, which are as wide as they get). Only what is above 220 Hz goes into the voices and makes way for them. Mix 0 = bit for bit the input |
| Delay | ST AG's `Space` delay, and new types (`dsp/DelayTypes.*`) | time or note (sync to the host tempo), feedback, tone, mix, ping-pong, and five types round one line, all as loud as Clean. **Clean**: Mod is a slow chorus on what is heard, both sides together up to 4, a quarter turn apart at 10; plain at 0. **Tape**: holds the peaks back softly, loses a little of both ends on every pass; Mod is wow, flutter and drift. **Analog**: a bucket brigade between a compressor and an expander, darker the longer the time; Mod swings its clock. **Smear**: ten allpasses in the loop dissolve the repeats; Mod is how far. **Reverse**: pieces as long as the time (60 ms at least) come back backwards, the first pick after a pause starts a new one; Mod is how softly they join. A new time glides (Tape and Analog like a motor and a clock), a new type fades in over 30 ms and plays on with what is in the line. From about 89 % feedback Tape and Analog go on by themselves, held by their own saturation; the others always die away |
| Reverb | Room, Hall, Plate: ST AG's `Space` reverb. Cloud, Shimmer: new (`dsp/Cloud.*`, `dsp/OctaveUp.*`). Spring: new (`dsp/SpringTank.*`), from the Glass amp's springs | type, pre-delay, size, decay (what 1 kHz takes to fall 60 dB), damping, mod, low, duck, mix. **Cloud**: eight moving allpasses a side, then a tank of 16 lines whose resonances never stand still; it comes up over about a third of a second, Size sets how slowly, Diffusion how smoothly. **Shimmer**: Cloud with the octave above growing in its loop. **Spring**: a tank of four springs a side, driven by Dwell. **Hold** (Cloud, Shimmer): see below. With Mod 4 and Low 5 Room, Hall and Plate are the plain `Space` reverb. A new type takes over in 30 ms and the old one rings out |
| Duck (Delay, Reverb) | new (`dsp/Ducker.*`) | a `Listener` in the engine hears the guitar after the gate and before the pedals, against its own last picks and not a threshold, so it works at any level and behind any amp; what is heard of the effect steps back while it plays (18 dB at 75 %, silent at 100 %) and swells back in the gaps, 1 to 2 s into a held note |
| Tuner | ST AG's `Tuner`, reworked | B0 to E6, within about half a cent, the first reading after 50 ms (D3 and up) to 125 ms (B0); it follows the partials of a stiff string, stays with a note that dies away in the mains hum and still reads a string tuned to it. While open the output is muted, unless Mute is off |

**Hold** (`rev_hold`). It takes a press and something that rings: a press into silence holds nothing. The held tail keeps its level for good; new notes stay out of it and are heard dry over it at every Mix. It belongs to the moment: a session opens with Hold off, and presets, A/B, undo and redo never change it. A kind without Hold, turning the reverb or the rack off, or taking the unit out ends it, in the engine and in the parameter, whether or not the window is open. From Cloud to Shimmer and back the tail stays. The host may automate it and is not argued with; when the host resets the plug-in the tail goes and the parameter stays, and the next click presses afresh (`holdAfresh`).

**Changes while it plays.** Every part is switched with a short fade, delay and reverb ring on. A new oversampling factor, or a used EQ band set to or from Spectral, needs new buffers and another latency: the message thread asks for the part, the audio thread fades it out and lets go of it, the message thread makes it anew and gives it back (the turns are described in `dsp/Engine.h`). A change that was begun is always finished. While nobody plays, and in a render between two blocks, the change is made under the host's callback lock. While rendering the cab waits for its designs, so two bounces are the same; the tuner, Delta and a soloed band are not heard in one.

**The host.** `reset()` and `releaseResources()` (any thread) empty every tail with the next block and start everything that moves by itself again. After a start or a reset the first note gets its echo and its space like any other. The told tail counts what is on, in the rack and at Mix above 0: Glass's springs, the cab's response with the room, `Delay::tailSeconds`, `Reverb::tailSeconds`, combined as the root of the sum of their squares, at least 0.3 s; it is infinite only while a tail is really held or a delay sings by itself. The board, the rack, impulse responses and presets are reported as something to save, once per change and never for a session the host restores itself.

**Speed and memory**, held by the tests. One more instance takes at most 17.5 MB at 48 kHz and 32 MB at 192 kHz; tables that are the same for every instance come from `dsp/Shared.h`, never from the audio thread. At 48 kHz a preset takes about 3 to 6 % of a core, with the Doubler up to about 8 %; with everything on at once the dearest 64-sample block stays under two thirds of its time at 192 kHz and 4x. Silence costs no more than playing, except in the amps (up to 13 % more).

## Parameters (IDs permanent)
Global: `in_gain` (-24..24 dB, 0), `gate_on` (on), `gate_thr` (-90..-20 dB, -62), `gate_str` (0..100 %,
100), `gate_rel` (1..300 ms, 15), `gate_listen` (off), `in_channel` (choice Auto, Left, Right, Stereo; Auto), `dbl_on` (off), `dbl_time`
(2..30 ms, 8: how far the two takes are apart on average), `dbl_loose` (0..100 %, 50: how much each note differs), `dbl_width` (0..100 %, 100),
`out_gain` (-24..24 dB, 0), `os` (choice 1x, 2x, 4x; 1x, which adds no latency; up to 0.1.2 it was 2x, and sessions keep the one they were saved with). Bypass as the shell does it. The session's own, never in a preset or an A/B
slot: bypass, `os`, `in_gain`, `in_channel`, `gate_listen`, `rev_hold`; the last two are off whenever a session opens. Not automatable: `os`,
`gate_listen`, a band's switch to Spectral.
Sections (the notch's double-click; off = their sound passes by): `pedals_on`, `cab_on`, `rack_on` (on). The amp's section is
`amp_power`, the EQ's `eq_on`. The cab also passes the amp's sound by, without a cab, while both mic sides are off.

Drive: `drv_on` (on), `drv_drive` (0..10, 3.8), `drv_tone` (0..10, 6.2), `drv_level` (0..10, 7.4).
Growl: `grl_on` (on), `grl_amount` (0..10, 3), `grl_level` (0..10, 5). Chug: `chg_on` (on), `chg_amount` (0..10, 5), `chg_freq`
(20..2500 Hz, 250). Transpose: `trn_on` (on), `trn_semi` (-24..24, 0). Thicken: `thk_on` (on), `thk_amount` (0..10, 5), `thk_cut`
(20..20000 Hz, 200). Bend: `bnd_on` (on), `bnd_range` (-24..24, 12), `bnd_pos` (0..100 %, 0). Squeeze: `sqz_on` (on),
`sqz_input` (0..10, 5), `sqz_output` (0..10, 5), `sqz_ratio` (4..20, 4), `sqz_attack` (0.02..0.8 ms, 0.2), `sqz_release` (50..1100 ms, 160),
`sqz_dry` (0..10, 0). Ember: `sft_on` (on), `sft_gain` (0..10, 4), `sft_tone` (0..10, 5), `sft_volume` (0..10, 5). Swirl: `phs_on` (on),
`phs_speed` (0..10, 3), `phs_fb` (Edge; off). A pedal plays only while it stands on
the board.

Amp: `amp_model` (choice: Tight, Reaper, Chime, Glass, Storm), `amp_power` (on), `amp_standby` (off), `amp_input` (choice: High, Low), `amp_gain` (0..10, 7.2),
`amp_bright` (off), `amp_crunch` (off), `amp_low` (0..10, 5.5), `amp_mid` (0..10, 3.8), `amp_high` (0..10, 6.4),
`amp_presence` (0..10, 5.8), `amp_resonance` (0..10, 5), `amp_master` (0..10, 4.5). Power and standby are every head's, the others
Tight's. Reaper has its own: `reaper_drive` (0..10, 7.2), `reaper_low`, `reaper_mid`, `reaper_high`, `reaper_presence`,
`reaper_volume` (0..10, 5). Chime: `chime_normal` (0..10, 0), `chime_brilliant` (5), `chime_low` (5), `chime_high` (5), `chime_cut` (3), `chime_volume` (5).
Glass: `glass_gain` (0..10, 4), `glass_bright` (off), `glass_low` (4), `glass_mid` (5), `glass_high` (6), `glass_reverb` (2.5), `glass_speed` (4),
`glass_depth` (0), `glass_volume` (5).
Storm: `brit_input` (choice: High, Low), `brit_gain` (0..10, 6), `brit_low` (5), `brit_mid` (6), `brit_high` (6), `brit_presence` (5),
`brit_master` (4).

Each mic side `X` = `l`, `r`: `micX_on` (on), `micX_model` (choice: Dynamic 57, Ribbon 121, Dynamic 421, Large 87, Small 84;
l = Dynamic 57, r = Ribbon 121), `cabX_model` (choice: 4x12 Modern, 4x12 Reaper, 2x12 Chime, 2x12 Glass, 4x12 Storm), `micX_speaker` (0..3; l = 0, r = 3), `micX_pos`
(0..1, 0 = cap centre, 1 = cone edge; l = 0.22 "Cap edge", r = 0.48 "Cone"), `micX_dist` (0..30 cm; l = 2, r = 15),
`micX_level` (-24..12 dB, 0), `micX_pan` (-100..100; l = -30, r = 30: wide enough to hear two mics, near enough that the image stays in the middle), `micX_room` (-60..0 dB, -60 = Off; l = -6,
r = Off), `micX_phase` (off).

EQ: `eq_on` and ST AG's manual band parameters with the prefix `eq_` (8 bands). The parameters' own defaults are six bands that
made up for the first cabs (low cut 58 Hz, bell 155 Hz Q 2 +1.8, bell 400 Hz Q 0.7 +4.5, bell 2.35 kHz Q 1.8 +5 dynamic range -3,
bell 3.85 kHz Q 1.5 -4.5, high cut 10 kHz). They stay in the list hosts know, but no sound uses them any more: Init and the presets
have the same bells flat, ready to be pulled (see "State", `FLAT`).

Compressor: `cmp_on`, `cmp_thr` (-60..0 dB, -18), `cmp_ratio` (1..20, 4), `cmp_attack` (0.1..100 ms, 10), `cmp_release`
(10..1000 ms, 120), `cmp_makeup` (0..24 dB, 0), `cmp_mix` (0..100 %, 100).
Chorus: `cho_on` (on), `cho_mode` (choice Classic, Ensemble, Wide; Classic), `cho_rate` (0.05..8 Hz, 0.5), `cho_depth` (0..10, 5), `cho_tone`
(0..10, 6), `cho_width` (0..100 %, 100), `cho_mix` (0..100 %, 50).
Delay: `dly_on`, `dly_type` (choice Clean, Tape, Analog, Smear, Reverse; Clean), `dly_time` (1..2000 ms, 380), `dly_sync` (on), `dly_note`
(choice 1/32 .. 1/2 with dotted and triplet; 1/8 dotted), `dly_fb` (0..95 %, 38), `dly_tone` (0..10, 6), `dly_mod` (0..10, 3), `dly_duck`
(0..100 %, 0), `dly_mix` (0..100 %, 24), `dly_pp` (off).
Reverb: `rev_on`, `rev_type` (choice Room, Hall, Plate, Cloud, Spring, Shimmer; Hall), `rev_pre` (0..200 ms, 20), `rev_size` (0..10, 6),
`rev_decay` (0.2..12 s, 2.4), `rev_damp` (0..10, 4.4), `rev_low` (0..10, 5: the low cut, 110 Hz at 5; in Cloud and Shimmer also how long the
lows ring), `rev_mod` (0..10, 4), `rev_duck` (0..100 %, 0), `rev_mix` (0..100 %, 20), `rev_hold` (off; Cloud, Shimmer), `rev_diffusion`
(0..10, 7; Cloud, Shimmer), `rev_shimmer` (0..10, 5; Shimmer), `rev_dwell` (0..10, 3; Spring).

## State
In `apvts.state` besides the parameters (they belong to presets): `pedals` (the board, left to right, of `transpose`, `bend`, `thicken`,
`squeeze`, `phaser` (Swirl), `chug`, `growl`, `soft` (Ember), `drive`; a new session has none), `rack` (top to bottom, of `comp`, `chorus`,
`delay`, `reverb`; a new session has `comp`), and per side an `IR` child (name, sample rate, samples) when a file is loaded.
In `uiState` (the session's): the view, the EQ's chosen band, display range and analyser, the noise the gate has learned and its display's
time, the cab link, the path of each side's impulse-response file (`irFileL`, `irFileR`; only to find the files beside it).

- **Sessions.** Hosts save and restore on any thread and may render at once. The shell does it (`st::ProcessorBase`; its
  ARCHITECTURE.md, "State"); ST Guitar has no mechanism of its own. `prepareState` puts a session or preset right before anything
  hears of it (missing parameters, broken values, and in a session Delta and Hold off); `sessionArrived` gives the sound the
  board, the rack and the impulse responses, and `takeFromSession` the gate its noise, before `setStateInformation` returns.
  `apvts.state` and `uiState` belong to the message thread: called there they have the session at once, called elsewhere they
  follow with its next turn, and what the host has automated by then stays. What is done in the window in between finds the
  session: undo has nothing to take back, a saved preset is all of it, and a preset or A/B that is opened then is the later one
  and counts.
  The shell also tells the host of what it can't see in the parameters (the board, the rack, an impulse response, another
  preset), so that it asks to save the project; not of its own restore.
- **Saved before a parameter existed.** A session or user preset without some of today's parameters opens with the sound it had:
  `StGuitarProcessor::fillIn` gives `dly_mod` 0 and `in_channel` Stereo, and everything else its default. A new parameter whose default
  changes the sound gets a line in that table. (The Doubler opens as today's.)
- **Saved before a knob had today's scale.** Two marks among the state's children say what a state already is: `MICS` (the mics are
  lined up, so Phase stays as it is) and `GAINS` (Tight's Gain and the Reaper's Drive on today's scales). A session or user preset
  without `GAINS` is put on them when it opens (`rescaleOldGains`): Gain and Master by `Amp::fromBarePot`, Drive by
  `Reaper::fromWiderDrive`, as the amps were then for the same sound; only what lay beyond the new travel comes close instead (Drive that was over 6.9 with
  a little less sustain and noise; Gain under 2.5, or under 5 with Crunch, as loud, with less treble if Bright is on). What a host has automated can't be moved.
- **Saved while the EQ made up for the first cabs.** `FLAT` among the state's children says that the EQ is of today. In a session, a
  user preset or Init without it, every bell that still stands at all of its defaults was never touched and goes flat
  (`flattenOldEq`); one set by hand stays.
- **Saved with the first amps** (up to 0.1.2). Tight, Chime, Glass and Storm were built anew after them, and every cab was tuned again. The knobs
  open with the numbers they had; the sound is the new amps', mostly with far more gain at the same number. Nothing converts it.

## Factory presets
Thirty-six in four categories; a session finds its preset by name, so new ones may stand anywhere in the list.

- **Rhythm** (12): Just the Amp (a new instance starts on it: Tight with little gain on its own cab, an empty board, a low cut at
  80 Hz and a high cut at 14 kHz, in the rack only a compressor with its Ratio at 1), Heavy Rhythm, Tight Doubled, Crunch Room, Ribbon
  Edge, Low Tuned, Growl Wall, Octave Below, Reaper Rhythm, Reaper Wide, Reaper Drop, Storm Crunch.
- **Clean** (10): Clean Space, Chime Jangle, Slow Swirl, Glass Clean, Glass Chorus, Glass Tremolo, Surf Springs, Storm Breaks, Tape
  Slap, Ember Glow.
- **Lead** (9): Lead Echo, Dark Repeats, Treadle Lead, Ducked Lead, Chime Pushed, Glass Edge, Storm Lead, Storm Swirl, Ember Blues.
- **Ambient** (5): Chime Cloud, Glass Shimmer, Swell Pad, Reverse Tide, Smear Drift. These are meant to ring on.

What the tests hold them to (`tests/PresetSoundTests.cpp`, `PresetTests.cpp`, `ImageTests.cpp`; a synthetic guitar at -9 dBFS peak):
- -18 LUFS for Rhythm (a rhythm part) and for Clean and Ambient (open chords), -16 LUFS for Lead (a line), each within 1.5 LU; peaks
  below -1 dBFS. Where the compressor is on, its Makeup gives back what it takes and Output sets the loudness, so switching the
  compressor or the whole rack off moves it by no more than 2 LU.
- Two seconds after the last note 30 dB down, Ambient 12 dB; between palm mutes a Rhythm preset at least 24 dB down; a Lead preset rests
  below -50 LUFS with the hum of a loud single coil.
- Rhythm is dry: no delay, at most a Room under 1 s. Doubled presets use Time below 10 ms and Width 100.
- Every preset is complete: it sounds the same whatever was loaded before. None turns on Hold or Delta.
- In mono with room and rack no third of an octave loses more than 2.5 dB (3.5 where the reverb's Mix is over 50 %; doubled ones 4.6,
  what two real takes lose).

## Window (window pixels; mockup units x 0.6875)
- Header 0..44 and footer 668..700 as the shell draws them. Footer: Bypass, Tuner | "1x oversampling, 0.0 ms latency" (a small arrow
  and a menu for the factor, which the settings have, too) | tempo.
- **Bar** (every picture): Input meter (x 22) and the filled slider Input (x 43..160, y 85..110, label above at y 77), Gate
  (x 176..293, switch at the right of its label), Doubler (x 807..924, switch, grey while off), Output (x 941..1057) and its
  meter (x 1066). The sliders are ST Vox's filled sliders (value inside, fill up to it, a line along its foot; from the middle
  for Input and Output) in the bar's red. **Notch**: the header reaches down in the middle (shoulders x 351..403 and 697..749,
  flat bottom y 114) holding the five view icons, line drawings at y 80, 60.5 apart around x 550: Pedals, Amp, Cab, EQ,
  Effects. White while their section plays, faded while it is off, never coloured; the chosen one has a soft light and a
  short line under it. No captions. A double-click on an icon turns that section
  off: its sound passes by, the icon fades (and its line, while chosen) and its view is veiled; another double-click
  turns it on.
- The meters have a scale with more room at the top (`onMeter`). Over each is a **clip light**: on when a sample reaches 0 dBFS, until it is
  clicked; its tooltip gives the highest peak since then. The input's meter has the **target zone**, -12 to -6 dBFS, green while the held
  peak is in it. **Marks** (`BarMark`): a lit "Delta" on the Gate fader while it is on, a lit "Muted" on the Output fader while the open
  tuner mutes; a click ends it.
- **Input's menu** (a click on its label or its meter): the side the guitar is on (Auto says what it uses now) and **Set Input Level**
  (`InputLevel`, its panel at x 14..330, y 121..225): it listens until it has heard 4 s of playing and sets `in_gain` so that the third
  loudest fifth of a second comes to -9 dBFS, one undo step; after 15 s without a note it ends. It says so when the interface clips or is
  too quiet for the fader. While only one side plays, a faint Left or Right stands at the end of the label's row.
- **Panels under the bar** (`BarPanel`: the gate's, the Doubler's, the input level's): one at a time; they ease in from under their
  fader. A small arrow by a label says that there is one: a drag sets the value, a click opens the panel (on the label at once, on the bar
  after 0.2 s, as it could be the first half of a double-click). Another click there, Esc or a click on the view behind closes it; undo,
  A/B, the presets, Bypass and the rest of the bar leave it open. The gate's or the Doubler's panel and the tuner are never open together,
  so that an output the tuner mutes is never hidden.
- **Doubler panel** (x 496..1056, y 121..437): two players, L and R, and the notes going out from them as rings, which are the guitar's own
  level running outwards. On every note one of them is later: its rings are red, and the band before them is by how much (larger than life).
  Width sets how far apart they stand; while the Doubler is off there is one, grey, in the middle. In silence the rings stand still as an
  example of Time and Loose. Below: the switch, Time, Loose, Width, and the last note in words ("Right 9.4 ms later"), or how far apart the
  notes will be. The notes come from `Doubler::getLook()`.
- **Gate panel** (x 44..604, y 121..437), ST DN's controls: the levels scrolling by with the threshold as a line
  to drag (white = goes on, red = taken away, dotted = the noise it has learned), the detection light, Threshold, Strength,
  Release, the live response, the display's time (2 to 16 s) and Delta (a click switches it, held down it is on until released; it
  ends when the panel closes).
- **Pedals** (1A): the board, grey; pedals stand on it in a row, left to right is the signal order; drag one to move it,
  right-click to take it off; its footswitch turns it on and off (the lamp); the dashed place after the last pedal adds one:
  it opens pictures of the pedals that are not on the board (`AddPicker`), two in a row, scrolling, without names; the one under
  the pointer glows, a click adds it, Esc or a click beside them closes them.
  A double-click on a pedal, beside its controls, turns it on and off, too. The board runs the whole width of the window and fades out over
  the last 110 px at each edge, with what stands there; it keeps its size and the pedals their spacing:
  what doesn't fit is reached by scrolling side to side (`Shelf`: trackpad, wheel, the bar under the board, or a pedal held at an
  end). Over a knob, up and down turns the knob. Bend's treadle is dragged up to press the toe down.
  Swirl has one large knob in the eye of a whirl of lines, along which seven small lights run out and back with the sweep.
  Captions of knobs, switches and lamps on pedals and in the rack are 12.5 units high (`hw::captionSize`), larger than in the pictures, and
  the contour lines flow round every one of them. While a knob is touched its value stands in place of its caption, on the amps, too.
- **Amp** (1B): the head, large, over the top of its cab, fading out downwards; every control on it works (knobs, Bright and
  Crunch switches, the High/Low jacks move the cable, the lamps, Standby, Power). At the foot, the **dock**
  (`Dock`, not in the pictures): a slim strip with small drawings of the amps, the one that plays lit over a dot. With the pointer on
  it, it opens over what is behind it, larger and with the names; the picture under the pointer lights up, and nothing moves while the
  pointer goes along it. It stays open while the pointer is on it or on a narrow margin round it, and closes 0.65 s after the
  pointer has gone (`Dock::linger`). On the cab's front, under the head, the **link button**: while it is lit ("Cab linked"),
  an amp picked in the dock brings its own cab, in one undo step. A click opens it, and a cab chosen by hand opens it too, so that
  cab stays; clicking it again brings the amp's cab. Automating the amp moves no cab. The button's state is the session's
  (`uiState`, `cabLink`), on by default. Each head has
  its own front (`AmpArt::layout`): Reaper's (`AmpArtReaper.cpp`) has cut corners, a window hung with a cloak's folds and a
  scythe across it that lights with the level, and on a plate below one input, six faceted knobs, a cut stone for a lamp and two
  levers. Chime's (`AmpArtChime.cpp`) has a lattice bent by the rings that spread from a bell, and long pointer knobs; Glass's
  (`AmpArtGlass.cpp`) a window of cut glass whose corners spark, eight skirted knobs, a Bright switch and a jewel; Storm's
  (`AmpArtBrit.cpp`) a window of clouds, rain and lightning that flares with the level, six knobs with a whirl on them, two inputs and a
  round lamp. What they share is in
  `AmpArtKit.h`. Squeeze's eight lights on the board show how far it is down; Ember has its lamp in the heart of a small fire.
- **Cab** (1C, 1D, 1E): the head on its cab in the middle (click the head to go to Amp); each mic drawn on its speaker, dragged
  over the cab's speakers to set speaker and position, with its L / R tag. The cabs (`AmpArtCab.cpp`) are all equally wide, so any two
  can stand as halves; a 2x12 has its two speakers side by side and is a little over half as tall as a 4x12. Next to a
  4x12 it stands on its side, as tall as that, both speakers on its half. The stack stands on the floor, so the head is lower on a
  2x12 (in the Amp view the head stays and the cab hangs from it). They take the look of their heads: cut corners and a cloak's folds parting round Reaper's speakers, Chime's
  lattice bent by the rings of its two, cut glass and sparks on Glass's, clouds, rain and a bolt between speakers that whirl on
  Storm's. A panel each side, in its cab's colour: the mic menu
  (models, then "Impulse response...") joined to its power button (drawn like the menu, never lit), four knobs like
  the amp's (Position, Distance, Level, Pan: value, then the engraved caption; their scale lit up to the value), Room send as a
  filled slider in the same lines that reads Off at the left, Phase. A side that is off is faded, without glow, and its mic on
  the cab fades too. When the two sides use different cabs (or one an impulse response), the cab is split down the
  middle by a wavy line and each half takes its side's cab colour (1D). The cabs are chosen in the dock at the foot, like the amps
  (the stack is a little smaller than in the pictures to leave it room): a click puts a cab on both sides, a right-click offers one
  side only, and while the sides differ L and R mark each side's. A side that plays a file keeps it when the other one's cab is
  picked with a plain click. A wav or aiff file dragged over the view goes to the side it is over, which lights up with the file's name and
  goes on if it was off. With a file loaded, the mic menu has "Previous" and "Next" for the files beside it, and the wheel over the name does
  the same. What is wrong with a file is said over its half of the cab.
- **EQ** (1F): the display framed like the mic panels; analyser of the output as lines under its edge; each band woven from thin
  lines, the chosen one lit; the curve glows; handles on it; the chosen band's panel floats over the display with the frequency
  along its arched top, Q / Gain / Depth as amp knobs, the shape and stereo menus, band switches and arrows. The ST EQ gestures. The wheel over a band turns Q (a cut's slope, one step; Shift = its Q),
  with Cmd the gain, with Alt or over the range's arrow the dynamic range; a right-click on the arrow opens the range's menu. A notch and a
  band pass are dragged up and down for their Q (`st::feel::pixelsPerOctave`). A range changed by hand (ring, wheel, typed) switches
  dynamics on in the same step. The panel stays while the pointer is on its
  frequency, then goes to its band. Shift + Cmd-click on a handle turns its gain over. Dynamics that are new to a band begin with a range
  of -1 dB, and its arrow stays clear of the handle however small the range. The panel stays right of the pen and analyser buttons.
- **Effects** (1G): the units on grey rails; drag a unit by its ears; double-click to turn it on or off; right-click to take it off; the rack
  keeps its size and scrolls up and down once more units are in it than fit (the three there are fit); the dashed place below adds a
  missing one from pictures like the board's, one in a row. The knobs stand in six columns, the same in every unit; the lesser ones stand two over each other (the pictures show an
  earlier arrangement). Compressor: gain reduction needle. Delay: the time and its note in the window, a lamp to click for each kind, Sync and
  Ping-pong switches. Chorus: the voices as they sway, a lamp for each mode. Reverb: a lamp for each kind, in two columns; what only some kinds
  have (Diffusion for Cloud and Shimmer, Dwell for Spring, Shimmer's own knob) comes and goes with the kind, and a large knob makes room for
  it. Hold is a button with its lamp in it, lit while a tail is really held; it rests, dimmed, where it does nothing. The lamp beside Duck
  shows how far the effect is held down. Tooltips say what a knob does for the chosen kind.

- **Tuner** (`TunerView`), over the view: the note, a strobe, the cents as a needle; the reference pitch (minus, plus, the wheel, or typed)
  and Mute.

## Controls, keys and undo
- **Controls.** Every control of a parameter derives from `stg::ParameterControl`. Typed values take a decimal comma or point, units in any
  case ("2k", "0.35 s"), "-inf", "off" and the names of choices; text without a value changes nothing; a click elsewhere takes what is typed.
  Fields open with `stg::openField`. **Wheel** (`st::feel`, `st::WheelTurn`): a notch is a small step, 0.2 dB or half
  a percent, Shift a quarter of it; a trackpad moves in proportion, and what comes after the fingers have left is ignored; a list
  steps once per notch, a switch never answers. A turn is one gesture and one undo step, and stays with what it began on while the
  pointer rests, also where
  that has moved away (a handle, the gate's line, a mic on the cab).
- **Undo.** What the plug-in does itself starts its step with `proc.beginUndoStep (name)`. What a gesture has set is in the history as soon
  as the gesture ends, so every control, menu and switch must end its gesture. Hold is never in the history. A click on Delta is a step, which
  redo brings back in its open panel only; held down (on until released) or ended with its panel it is none.
- **Esc** closes one thing at a time, the topmost, in the window that has the keyboard: a field being typed in, the multiview, a panel of
  the bar, the tuner, then what the view has open or going on (`ViewBase::closeTopmost`; a pedal or unit being dragged goes back first of
  all). The plug-in takes the key only when it closed something. Handled in `StGuitarEditor::keyPressed`.
- **Keys** belong to the host. The plug-in takes them only in a field that is being typed in, Delete and Backspace in the EQ's display
  while a band is chosen, Esc as above, and the shell's undo and redo. No button and no list keeps the keyboard focus after a click.
- **Screen readers.** Each control has its parameter's name, its value as text, up and down or press, and its menu. Parts that are no
  parameter's control (the notch, the docks, the marks, the places to add something, the tuner) use `SpokenPart`; a control that opens
  something overrides `opens()` and `press()`.
- **Windows come and go.** Closing one ends the tuner and Delta. What a menu does can come after its window has closed: its entries hold the
  processor, or a `SafePointer` to the view. A view nobody has looked at for 20 s frees its images (`ViewBase::release`); they are drawn again
  when the pointer rests on its icon.

## Drawing (how the line art is made)
- Hardware is drawn in thin lines: each line in a very low tint of the part's colour (`style::rest`) with its own opacity, plus
  the same lines in the full colour at opacity `0.55 x level`, where level follows the part's output (smoothed, about 0.7 at a
  normal level; 0 = the low tint alone). So a device is never plain grey; only what has no colour of its own is. Lit things
  (on, the value, the chosen) are the colour mixed a little toward white, with a blurred copy under them. Outlines get a soft halo
  in the colour (5 px wide, blurred 8 px, opacity `0.26 x level`).
- The swirling lines are contour fields: a distance field from the outline inwards combined (smooth minimum) with the features to
  flow round (knobs, windows, text), cut by marching squares and smoothed. See `contours`, `sdRR`, `sdC` in
  `mockup/gtr/amp3.mjs`, `stack` in `amp5.mjs`, `field` in `hw.mjs`, `side` in `ui10.mjs`.
- Make the fields and paths once per size (message thread or a worker), draw them into cached images (resting layer, colour layer,
  lit layer), and at frame time only composite those with the level's opacity. Never rebuild a field per frame.
- The lines on the heads' fronts move a little while the amp sounds (`art/Drift.*`), each head in its own way: Tight's current swells,
  Reaper's cloak sways from its upper edge, Chime's sound runs outwards through cloth and rings, Glass's facets shift, Storm's clouds
  drift and gusts run down its rain. By about five units at most, in turns of 2.5 to 9 s; what they flow round (controls, scythe, bell,
  lightning) stays where it is, and their ends slide along the frame, never over it. Between two ways of moving (Storm's clouds and its
  rain) the step has to be a wide one, or the lines in it break. Nothing is drawn anew for it: the finished picture is bent by a few waves,
  worked out once per size at a coarse grid, some 30 times a second. Empty places are left out, and the pixels are computed four at a time
  (`Four` in `art/Pixels.h`): about 1 ms for each new picture. In silence they glide to a stop, and nothing is drawn.

## Where things are
| Files | What |
|---|---|
| `Source/Params.*`, `PluginProcessor.*`, `FactoryPresets.*` | parameters, state, presets, the host |
| `Source/dsp/Settings.h`, `Engine.*` | what the engine is told; the chain |
| `dsp/Channels.*`, `Gate.*`, `Doubler.*`, `Ducker.*`, `Tuner.*` | what listens to the guitar itself |
| `dsp/Pedals.*`, `Drive.*`, `SoftDrive.*`, `Phaser.*`, `Shifter.*`, `TapTools.*` | the pedals |
| `dsp/Amps.*`, `Amp.*`, `Reaper.*`, `Chime.*`, `Glass.*`, `Brit.*`, `Spring.*`, `HeadKit.h`, `AmpBlocks.h` | the amps |
| `dsp/Cab.*`, `CabDesign.*`, `CabFile.*`, `Room.*` | the cab, its mics and files |
| `dsp/Eq*.*`, `SpectralFrames.*` | the EQ |
| `dsp/Rack*.*`, `DelayTypes.*`, `Cloud.*`, `OctaveUp.*`, `SpringTank.*`, `ReverbTools.*` | the rack |
| `dsp/Shared.*` | tables every instance shares |
| `ui/Editor.*`, `Bar.*`, `BarPanel.*`, `GatePanel.*`, `DoublerPanel.*`, `InputLevel.*`, `TunerView.*` | the window, the bar and its panels |
| `ui/ParameterControl.*`, `SpokenPart.h`, `Style.*`, `ViewBase.h`, `ViewState.h`, `Source/art/*` | what every view builds on |
| `ui/PedalsView.*`, `PedalArt.*`, `PedalKit.*`, `EffectsView.*`, `RackArt.*`, `AddPicker.*`, `Shelf.*` | pedals and rack |
| `ui/AmpView.*`, `AmpArt*.*`, `AmpControls.*`, `CabView.*`, `MicPanel.*`, `MicArt.*`, `Dock*.*` | amp and cab |
| `ui/EqView.*`, `Eq*.*` | the EQ |

## Verify
`StGuitarPluginTests [--list] [--only a,b]` runs every suite in `tests/`; `--snapshot <dir> [--shot TEXT]` renders the window in each view and
state at 2x: look at them next to `docs/design`.

- **Time.** Measure with `test::leastMs (work, runs)` (the thread's own CPU time, the least of several runs) and compare with `test::within`,
  which applies the shell's `st::paintTimeSlack()`; never the wall clock. `test::frameTime` checks a view's frames, `test::watch` counts what
  is drawn. Suites that design many cabs hold a `HeldTables`.
- **Playing.** `tests/Guitar.h` strums, `tests/Phrases.h` plays mutes, power chords, open chords and lines with hum, `tests/Loudness.h` reads
  loudness and true peak. The test guitar starts anew with each suite. `STG_PRESET_TABLE=0` leaves the table of the presets' loudness out,
  `STG_PRESET_TABLE=<folder>` also writes what they played.
- **Threads.** `STG_STRESS_SECONDS=<n>` makes "robust: everything at once" run longer and `STG_RESTORES=<n>` restores more sessions from a second
  thread; both are meant for a build with `-fsanitize=thread`, where only the framework's own latency integer is reported.
- **Other systems.** No variable of a suite may be named like a function of the system (`listen`), and vectors are filled with `load4`, never with a
  list of four values: neither compiles on Windows. A lambda takes no name of an `auto [a, b]` along (clang 15, Linux). A type that two base
  classes both have is written in full (`juce::AudioProcessorListener::ChangeDetails`).
  A wheel or a trackpad is sent with `test::wheelMove`, which knows what each system sends; what is heard through the cab is preceded by
  `test::waitForCab`, or a slow machine still hears the cab before; `test::runMessages` lets timers run on all three.

 `auval -v aufx Stgr StAu`. Plug-in code `Stgr`, bundle id
`com.staudio.stguitar`: permanent.
