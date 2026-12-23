# ST Guitar: what it is and how it is built

A guitar amp plug-in of the ST family: pedals on a board, an amp head, its cab with two microphones, an EQ and a rack of effects,
each in its own view. Design approved by David on 2026-12-20: `docs/design/1A` to `1G` (2000 x 1273 px). The window is
1100 x 700 like ST AG: **1 picture pixel = 0.55 window pixels**. The pictures were drawn from the sources in `docs/design/mockup`
(run `node gtr/one13.mjs` there); their numbers are in a 1600 x 1018 frame: **1 mockup unit = 0.6875 window pixels**. Where
the text and a picture disagree, the picture wins; where a picture and its source disagree, the picture wins.

Never mention other companies, their products, presets or artwork: not in code, comments, docs, tests, names or commit messages.
Amps, cabs and pedals have our own names; microphones are called by type and number only (`micName`, as in ST AG).

## First version: what is built
Only these, even where a picture shows more:
- Pedals: the green **Drive** (a mid-hump overdrive), **Growl** (low dirt under the guitar), **Chug** (takes the boom out of each
  pick), **Transpose** (the whole guitar up or down), **Thicken** (the octave below), **Bend** (a pitch treadle), **Squeeze**
  (a fast compressor) and **Ember** (a soft, wide overdrive with little gain). The Add pedal
  place offers the ones not on the board (the pitch pedals first, then Squeeze, the dirt last) and puts the chosen one at the end
  of the chain.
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
- Rack: Compressor, Delay, Reverb.
- Global: Input, Gate, Doubler, Output, the meters, Bypass, Tuner, oversampling.

## Rules that hold everywhere
- Read `../st-shell/CLAUDE.md`, and for anything on screen `../st-shell/docs/DESIGN.md` ("Silk style") and `docs/COMPONENTS.md`
  there. ST Guitar needs the shell's branch `claude/silk-redesign` (pass `-DST_SHELL_DIR=<a checkout of it>`).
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
  | Compressor | orange `#f3a14b` |
  | Delay | blue `#62a6f5` |
  | Reverb | purple `#a873f2` |
  | pedal board, rack rails, a side that is off, an impulse-response cab | grey (lines only, no glow) |
  | a mic panel | the colour of the cab on its side |
- Gestures of the family on every control: drag, Shift = fine, double-click types a value, Cmd-click (Ctrl on Windows) or
  Alt-click resets, wheel nudges, right-click menu. Every control has a tooltip. Menus with `st::showMenu`.
- Nothing pops: things ease with the frame's `dt` (`st::FrameClock`). Repaint only what changed. A frame of the whole window
  stays under 10 ms at 2x.
- Audio thread: no allocation, locks, logging or files. Chunks of at most 64 samples, always two channels (mono input is copied).
  Anything that glides is smoothed. Works at 44.1 to 192 kHz with the same sound.
- A part that is off gives back its input bit for bit (after a short fade) and costs next to nothing.
- Parameter IDs, ranges and the order of choices are permanent once on main. So are the public interfaces in `Source/dsp/*.h`.

## Sound
Signal flow (`dsp/Engine.*`): **Input gain -> Gate -> pedals in board order -> amp -> cab (two mics + room) -> EQ -> Doubler
-> rack units in rack order -> Output gain**. The pedals and the amp run oversampled (Oversampling in the footer: 1x, 2x (default),
4x). The latency shown in the footer is what the plug-in reports. A DI guitar peaks around -12 to -6 dBFS; at the default
settings the output is about as loud as the input.

| Part | Made from | Notes |
|---|---|---|
| Gate | ST DN's `Denoiser` | before the pedals, keyed on the input: a full-band expander and five high shelves (250 Hz .. 6 kHz) in series, each with its own detector, so a ringing note keeps the range it needs while the hiss above it goes down; a pick opens all at once. What stays below the threshold is learned as the noise's shape (kept with the session). Threshold, Strength (100 %: the bar's gate shuts fully), Release, Delta = hear what is taken away. Zero latency. |
| Growl | new | boosted 24 dB (the lows up to 20 dB more), clipped hard at full scale with its aliasing taken out, mixed with the guitar as it came in; Growl = how much, Level = the pedal's volume (5 = as it is) |
| Chug | new | split at Freq (12 dB/oct each side); a pick turns the lower half down at once, it comes back along an S-curve; Chug sets how long that takes, up to about a quarter of a second. Follows the picking, not the level. |
| Transpose, Bend, Thicken | new, one shared `Shifter` | a tap reads a short delay line at another speed and jumps to a place where the wave looks the same (correlation, one period or a chord's common one), crossfaded; a pick pulls it straight to the present. No latency reported: on time when shifting down, 2 to 4 ms late when shifting up. 0 semitones = bit for bit the input. Bend's treadle sweeps from the guitar's own pitch to Range. Thicken mixes the octave below, low-passed at High Cut, at equal power. |
| Squeeze | new | a fast compressor whose detector listens to what it has already turned down: threshold -20 dBFS (a little higher at firmer ratios), 4:1 to 20:1 with a soft knee, Attack 0.02 to 0.8 ms, Release 50 to 1100 ms and up to 0.3 s longer after a long squeeze. Input drives the guitar into it, Output sets the level after it (4 dB a step), Dry mixes the untouched guitar back under it. The further it is down the more second harmonic it adds. Both channels go down together. Its lights show 1 to 20 dB. |
| Drive | new | the circuit itself, solved per sample: the gain loop with its diodes, its small cap and the Drive pot in one equation (only the mids above ~720 Hz drive the clipping, the clean signal is added back), then the exact tone stage, level. Level at noon is about unity at Drive 0. |
| Ember | new (`dsp/SoftDrive.*`) | the circuit itself: a first amplifier that lifts the top, the Gain pot on both sides of it (more feedback here, less resistance in front of the next), a second one with 220k beside 6.8k and two pairs of diodes in its feedback, so it bends softly and goes on growing when the strings are hit harder; then its Tone network and Volume. No hump: at Gain 7 5 kHz stands 5 dB higher against 1 kHz than in the Drive, 100 Hz 1.5 dB. Clean at Gain 4 when played softly (330 Hz: harmonics 76 dB down at -40 dBFS, 30 dB at -20, 18 dB at -6). Volume 5 is about unity at the default Gain, 10 is 15 dB more, to push the amp. Before the Drive in the signal. Follows the parts' equations within 0.5 dB; its curves are antialiased, 176 kHz or more inside. |
| Tight (amp) | new | high input (Lo = -6 dB); five triode stages in volts, their curves solved once from the tube's equations and the parts around it, with the coupling caps charged by grid current, a cathode voltage that moves, and a loss with its low-pass in front of every grid (so the gain doesn't hiss). The third stage is biased cold and cuts one half of the wave off. Bright = treble boost before the gain, Crunch = the third and fourth stage left out (looser, less gain); passive bass/mid/treble tone stack after the preamp; power amp: push-pull in a real feedback loop with the cab's impedance as its load, driven by Master; Presence and Resonance take feedback away in the highs and the lows; sag. Runs at 176 kHz or more inside, its curves antialiased. Power off: the amp is left out, the guitar goes straight on to the cab. Standby: the amp is silent (fade), the lamps dim. |
| Reaper (amp) | new (`dsp/Reaper.*`) | tight and very saturated, equally loud however hard it is driven: a gentle clip, a filter (lows out, mids up), Drive (0 to 79 dB), a soft-kneed clip, a voicing filter that puts the weight back, a three-band leveller (splits at 69 Hz and 2.19 kHz; lifts what is quiet, holds what is loud), a last filter. Then the tone knobs, 5 = flat: Low, Mid and High are bells at 50 Hz, 666 Hz and 4.18 kHz, Presence a high shelf at 7.8 kHz, 12 dB either way; Volume is 6 dB a step (5 = as loud as Tight). Runs at 176 kHz or more inside, its clips antialiased. Power and Standby as Tight. `Amps` runs the head that is chosen; changing it crossfades (12 ms). |
| Chime (amp) | new (`dsp/Chime.*`) | the circuit in volts, with Tight's tube stages: two channels side by side, Normal (one stage) and Brilliant (a bright cap on its volume, a second stage, then Low and High), mixed into a long-tailed splitter; Cut darkens between the splitter and four power tubes that bias themselves, with no feedback around them, so they break up early and softly and the speaker's impedance is heard in full. Low and High take the mids with them, as there. Volume comes after everything, 6 dB a step (5 = about as loud as Tight). Runs at 176 kHz or more inside. |
| Glass (amp) | new (`dsp/Glass.*`, `dsp/Spring.*`) | the circuit in volts: a stage, Low, Mid and High, Gain with its Bright cap, a second stage, the springs' send and return, a third stage, the tremolo, a splitter and power tubes with a fixed bias inside a feedback loop, which keeps it clean until about -20 dBFS at Gain 4. Reverb: four springs of dispersive delays that fall 60 dB in about two seconds, driven after Gain. Tremolo: a lamp and a light cell (Speed 2.4 to 9.6 Hz, down fast and back slowly), off at Depth 0. Volume as Chime's. |
| Storm (amp) | new (`dsp/Brit.*`) | the circuit in volts, with Tight's tube stages: Input High goes through one more stage than Low (34 dB more gain), then Gain with its bright cap, a stage biased cold that cuts one half of the wave, a third stage and a follower that drives Low, Mid and High (the network solved exactly, the knobs taking from each other as there), Master, a splitter and four power tubes in a feedback loop with the cab as their load; Presence takes feedback away in the highs. Clean at Gain 6 only when the guitar's volume is down (440 Hz: harmonics 29 dB down at -40 dBFS, 7 dB down at -14 dBFS); above Master 4 the power tubes give weight instead of level. The supply voltages are not published and are assumed. Runs at 176 kHz or more inside. |
| Cab and mics | new, on ST AG's `MicDesigner` / `MicConvolver` approach | each side designs one impulse response on a worker thread from cab + speaker + mic + position + distance: a magnitude curve on a log grid (a large closed box: a low thump near 100 Hz, its box modes, a scoop around 430 Hz, the speakers' two upper-mid peaks, a steep edge near 5 kHz, and narrow cone modes that differ per speaker; mic response; cap = brighter, cone edge = darker; close = proximity bass for directional mics, far = less bass, more early reflections; the neighbouring speakers and the edge of the baffle arrive a little later), and one phase for all: **whatever the mics, their places and distances, both sides are in phase.** The direct sound of every design starts at the same moment (0.3 ms, as if every mic were 10 cm away; not reported as latency) and the same way round; in the mids and highs all mics share one phase curve, in the lows they come close to it. Distance changes the tone and the reflections, never the time. Phase is a deliberate flip by hand, off in the defaults and in every preset; what was saved before the mics were lined up (no `MICS` child in the state) starts with it off. Part of the design is a curve for the head that drives it (`CabDesign::headDb`), so that picking a head sounds right with the EQ as it is: behind Tight less thump (-6.5 dB at 80 Hz) and more mids (+6.5 dB at 860 Hz), behind Reaper less thump (-3.8 dB at 86 Hz), a little more body (+2.9 dB at 345 Hz) and less presence (-5.3 dB at 2.25 kHz, -6.6 dB at 6.4 kHz), behind Chime and Glass far less thump (-12.5 and -6.5 dB at 118 Hz, as from an open box) and more mids (+6 dB at 870 Hz, +3 dB at 620 Hz), Chime with a brighter top (+5.5 dB at 3.55 kHz), Glass with a softer one, behind Storm a little less thump (-1.5 dB at 118 Hz), more mids (+4.5 dB at 760 Hz) and a slightly softer top; no curve with the amp off. Those are the curves on the 4x12 Modern; on the other cabs each head has its own, since part of it is in the cab already, and every head is as loud on each of them (within 0.6 dB). The later cabs' lows are lined up with the first cab's too, so two sides with different cabs add up (the worst pair of settings loses 3 dB in one third of an octave); that costs the open cabs some accuracy in their lowest octaves: with a mic far away they keep more lows than drawn. A 2x12 has two speakers on a diagonal (Chime upper left and lower right, Glass lower left and upper right); a mic set to an empty place stands at the speaker in the same column (`cabPlace`). Zero-latency convolution, crossfaded on change. An impulse-response file replaces cab + mic of its side, the head's curve included (wav/aiff, resampled, lined up with the other side: silence in front goes, reversed polarity is turned round, a linear-phase file becomes minimum phase; at most 1 s, kept in the state so a session opens without the file). |
| Room | shell `Reverb`, small room | fed by each mic's room send (Off at the left end), returned in stereo |
| EQ | ST AG's port of ST EQ's `Engine` in zero latency (`Source/dsp/Eq*` there) | 8 bands, dynamics, depth, stereo placement; no profile layer |
| Doubler | ST AG's Widen, Doubled mode | a second take at `dbl_time`, drifting a little, mono-safe |
| Compressor | ST AG's `Dynamics` (from ST Vox's compressor), one style | threshold, ratio, attack, release, makeup, mix; gain reduction for the meter |
| Delay | ST AG's `Space` delay, clean | time or note (sync to the host tempo), feedback, tone, mix, ping-pong |
| Reverb | ST AG's `Space` reverb | Room, Hall, Plate; pre-delay, size, decay, damping, mix |
| Tuner | ST AG's `Tuner` | down to 55 Hz; while open the output is muted |

## Parameters (IDs permanent)
Global: `in_gain` (-24..24 dB, 0), `gate_on` (on), `gate_thr` (-90..-20 dB, -62), `gate_str` (0..100 %,
100), `gate_rel` (1..300 ms, 15), `gate_listen` (off; not in presets), `dbl_on` (off), `dbl_time` (2..30 ms, 8),
`out_gain` (-24..24 dB, 0), `os` (choice 1x, 2x, 4x; 2x). Bypass as the shell does it.
Sections (the notch's double-click; off = their sound passes by): `pedals_on`, `cab_on`, `rack_on` (on). The amp's section is
`amp_power`, the EQ's `eq_on`. The cab also passes the amp's sound by, without a cab, while both mic sides are off.

Drive: `drv_on` (on), `drv_drive` (0..10, 3.8), `drv_tone` (0..10, 6.2), `drv_level` (0..10, 7.4).
Growl: `grl_on` (on), `grl_amount` (0..10, 3), `grl_level` (0..10, 5). Chug: `chg_on` (on), `chg_amount` (0..10, 5), `chg_freq`
(20..2500 Hz, 250). Transpose: `trn_on` (on), `trn_semi` (-24..24, 0). Thicken: `thk_on` (on), `thk_amount` (0..10, 5), `thk_cut`
(20..20000 Hz, 200). Bend: `bnd_on` (on), `bnd_range` (-24..24, 12), `bnd_pos` (0..100 %, 0). Squeeze: `sqz_on` (on),
`sqz_input` (0..10, 5), `sqz_output` (0..10, 5), `sqz_ratio` (4..20, 4), `sqz_attack` (0.02..0.8 ms, 0.2), `sqz_release` (50..1100 ms, 160),
`sqz_dry` (0..10, 0). Ember: `sft_on` (on), `sft_gain` (0..10, 4), `sft_tone` (0..10, 5), `sft_volume` (0..10, 5). A pedal plays only while it stands on
the board.

Amp: `amp_model` (choice: Tight, Reaper, Chime, Glass, Storm), `amp_power` (on), `amp_standby` (off), `amp_input` (choice: High, Low), `amp_gain` (0..10, 7.2),
`amp_bright` (off), `amp_crunch` (off), `amp_low` (0..10, 5.5), `amp_mid` (0..10, 3.8), `amp_high` (0..10, 6.4),
`amp_presence` (0..10, 5.8), `amp_resonance` (0..10, 5), `amp_master` (0..10, 4.5). Power and standby are every head's, the others
Tight's. Reaper has its own: `reaper_drive`, `reaper_low`, `reaper_mid`, `reaper_high`, `reaper_presence`, `reaper_volume`
(0..10, 5). Chime: `chime_normal` (0..10, 0), `chime_brilliant` (5), `chime_low` (5), `chime_high` (5), `chime_cut` (3), `chime_volume` (5).
Glass: `glass_gain` (0..10, 4), `glass_bright` (off), `glass_low` (4), `glass_mid` (5), `glass_high` (6), `glass_reverb` (2.5), `glass_speed` (4),
`glass_depth` (0), `glass_volume` (5).
Storm: `brit_input` (choice: High, Low), `brit_gain` (0..10, 6), `brit_low` (5), `brit_mid` (6), `brit_high` (6), `brit_presence` (5),
`brit_master` (4).

Each mic side `X` = `l`, `r`: `micX_on` (on), `micX_model` (choice: Dynamic 57, Ribbon 121, Dynamic 421, Large 87, Small 84;
l = Dynamic 57, r = Ribbon 121), `cabX_model` (choice: 4x12 Modern, 4x12 Reaper, 2x12 Chime, 2x12 Glass, 4x12 Storm), `micX_speaker` (0..3; l = 0, r = 3), `micX_pos`
(0..1, 0 = cap centre, 1 = cone edge; l = 0.22 "Cap edge", r = 0.48 "Cone"), `micX_dist` (0..30 cm; l = 2, r = 15),
`micX_level` (-24..12 dB, 0), `micX_pan` (-100..100; l = -30, r = 30: wide enough to hear two mics, near enough that the image stays in the middle), `micX_room` (-60..0 dB, -60 = Off; l = -6,
r = Off), `micX_phase` (off).

EQ: `eq_on` and ST AG's manual band parameters with the prefix `eq_` (8 bands). Defaults: six bands, chosen together with
the amp and the cab's two microphones at their defaults, no longer those drawn in 1F (low cut 58 Hz, bell 155 Hz Q 2 +1.8, bell
400 Hz Q 0.7 +4.5, bell 2.35 kHz Q 1.8 +5 dynamic range -3, bell 3.85 kHz Q 1.5 -4.5, high cut 10 kHz).

Compressor: `cmp_on`, `cmp_thr` (-60..0 dB, -18), `cmp_ratio` (1..20, 4), `cmp_attack` (0.1..100 ms, 10), `cmp_release`
(10..1000 ms, 120), `cmp_makeup` (0..24 dB, 0), `cmp_mix` (0..100 %, 100).
Delay: `dly_on`, `dly_time` (1..2000 ms, 380), `dly_sync` (on), `dly_note` (choice 1/32 .. 1/2 with dotted and triplet; 1/8
dotted), `dly_fb` (0..95 %, 38), `dly_tone` (0..10, 6), `dly_mix` (0..100 %, 24), `dly_pp` (off).
Reverb: `rev_on`, `rev_type` (choice Room, Hall, Plate; Hall), `rev_pre` (0..200 ms, 20), `rev_size` (0..10, 6), `rev_decay`
(0.2..12 s, 2.4), `rev_damp` (0..10, 4.4), `rev_mix` (0..100 %, 20).

In `apvts.state` besides the parameters (they belong to presets): `pedals` (the board, left to right, of `transpose`, `bend`, `thicken`, `squeeze`, `chug`,
`growl`, `soft` (Ember), `drive`; a new session has `drive`), `rack` (top to
bottom: `comp,delay,reverb`), and per side an `IR` child (name, sample rate, samples) when a file is loaded. In `uiState`: the
view, the EQ's chosen band, the noise the gate has learned and its display's time. Factory presets: Heavy Rhythm (the pictures),
and twenty-one more of our own.

## Window (window pixels; mockup units x 0.6875)
- Header 0..44 and footer 668..700 as the shell draws them. Footer: Bypass, Tuner | "2x oversampling, 1.3 ms latency" (a menu
  for the factor) | tempo.
- **Bar** (every picture): Input meter (x 22) and the filled slider Input (x 43..160, y 85..110, label above at y 77), Gate
  (x 176..293, switch at the right of its label), Doubler (x 807..924, switch, grey while off), Output (x 941..1057) and its
  meter (x 1066). The sliders are ST Vox's filled sliders (value inside, fill up to it, a line along its foot; from the middle
  for Input and Output) in the bar's red. **Notch**: the header reaches down in the middle (shoulders x 351..403 and 697..749,
  flat bottom y 114) holding the five view icons, line drawings at y 80, 60.5 apart around x 550: Pedals, Amp, Cab, EQ,
  Effects. White while their section plays, faded while it is off, never coloured; the chosen one has a soft light and a
  short line under it. No captions. A double-click on an icon turns that section
  off: its sound passes by, the icon fades (and its line, while chosen) and its view is veiled; another double-click
  turns it on.
- **Gate panel**: a click on the Gate fader (without a drag; a small arrow by its label says so) opens ST DN's controls under it
  (x 44..604, y 121..437), another click, Esc or a click on the view behind closes it: the levels scrolling by with the threshold as a line
  to drag (white = goes on, red = taken away, dotted = the noise it has learned), the detection light, Threshold, Strength,
  Release, the live response, the display's time (2 to 16 s) and Delta (ends when the panel closes).
- **Pedals** (1A): the board, grey; pedals stand on it in a row, left to right is the signal order; drag one to move it,
  right-click to take it off; its footswitch turns it on and off (the lamp); the dashed place after the last pedal adds one:
  it opens pictures of the pedals that are not on the board (`AddPicker`), two in a row, scrolling, without names; the one under
  the pointer glows, a click adds it, Esc or a click beside them closes them.
  A double-click on a pedal, beside its controls, turns it on and off, too. The board runs the whole width of the window and fades out over
  the last 110 px at each edge, with what stands there; it keeps its size and the pedals their spacing:
  what doesn't fit is reached by scrolling side to side (`Shelf`: trackpad, wheel, the bar under the board, or a pedal held at an
  end). Over a knob, up and down turns the knob. Bend's treadle is dragged up to press the toe down.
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
  picked with a plain click.
- **EQ** (1F): the display framed like the mic panels; analyser of the output as lines under its edge; each band woven from thin
  lines, the chosen one lit; the curve glows; handles on it; the chosen band's panel floats over the display with the frequency
  along its arched top, Q / Gain / Depth as amp knobs, the shape and stereo menus, band switches and arrows. The ST EQ gestures.
- **Effects** (1G): the units on grey rails; drag a unit by its ears; double-click to turn it on or off; right-click to take it off; the rack
  keeps its size and scrolls up and down once more units are in it than fit (the three there are fit); the dashed place below adds a
  missing one from pictures like the board's, one in a row. Compressor: gain reduction needle; Delay: the time and its note in the window, Sync and Ping-pong switches;
  Reverb: Room / Hall / Plate lamps to click.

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

## Who owns what
`Source/Params.*`, `Source/PluginProcessor.*`, `Source/dsp/Settings.h`, `Source/dsp/Engine.*`, `Source/ui/Style.*`,
`Source/ui/ViewState.h`, `Source/ui/Editor.*`, `Source/ui/Bar.*` and `Source/art/*` (the line kit) belong to the foundation.
After it, each branch owns its own files and touches the others' only through their headers:

| Branch | Files |
|---|---|
| `build/amp` | `dsp/Drive.*`, `dsp/SoftDrive.*`, `dsp/Amp.*`, `dsp/Reaper.*`, `dsp/Chime.*`, `dsp/Glass.*`, `dsp/Spring.*`, `dsp/Brit.*`, `dsp/HeadKit.h`, `dsp/Amps.*`, `tests/AmpTests.cpp`, `tests/ReaperTests.cpp`, `tests/CleanAmpTests.cpp`, `tests/BritTests.cpp`, `tests/EmberTests.cpp` |
| `build/cab` | `dsp/Cab.*`, `dsp/CabDesign.*`, `dsp/Room.*`, `tests/CabTests.cpp` |
| `build/fx` | `dsp/Eq*.*`, `dsp/Rack.*` (+ its parts), `dsp/Gate.*`, `dsp/Doubler.*`, `dsp/Tuner.*`, `tests/FxTests.cpp`, `tests/EqTests.cpp` |
| `build/amp-view` | `ui/AmpArt.*`, `ui/AmpArtReaper.cpp`, `ui/AmpArtChime.cpp`, `ui/AmpArtGlass.cpp`, `ui/AmpArtBrit.cpp`, `ui/AmpArtCab.cpp`, `ui/AmpArtKit.h`, `ui/Dock.*`, `ui/DockPictures.cpp`, `ui/AmpView.*`, `ui/CabView.*`, `ui/MicPanel.*`, `tests/AmpViewTests.cpp` |
| `build/views` | `ui/PedalsView.*`, `ui/PedalArt.*`, `ui/AddPicker.*`, `ui/Shelf.*`, `ui/EffectsView.*`, `ui/RackArt.*`, `ui/TunerView.*`, `tests/ViewTests.cpp` |
| `build/eq-view` | `ui/EqView.*` (+ its parts, `ui/Eq*.*`), `tests/EqViewTests.cpp` |

## Verify
`StGuitarPluginTests [--list] [--only a,b]` runs every suite in `tests/`; `--snapshot <dir>` renders the window in each view and
state at 2x: look at them next to `docs/design`. `auval -v aufx Stgr StAu`. Plug-in code `Stgr`, bundle id
`com.staudio.stguitar`: permanent.
