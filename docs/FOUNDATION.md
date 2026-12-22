# ST Guitar: the foundation, and how to build on it

The foundation is everything the parts share: the parameters, the engine that runs the whole chain, the processor (state,
presets), the window (header, bar, notch, footer, views that fade into each other), the line kit the hardware is drawn with,
and the tests. Every part behind it is a **stub with its final interface**: it passes sound through (or does the least that
keeps the chain honest), so the plug-in builds, validates and plays from the first commit. Each branch then fills in its own
files (see "Who owns what" in [SPEC.md](SPEC.md)) and touches the others only through their headers.

Read [SPEC.md](SPEC.md) for what to build and st-shell's `CLAUDE.md` and `docs/` for the family's rules. The pictures are in [design/](design) (`1A` pedals, `1B` amp, `1C`-`1E` cab, `1F` EQ, `1G` effects); their
sources, with every number, in [design/mockup/gtr](design/mockup/gtr).

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTGUITAR_BUILD_TESTS=ON -DCMAKE_OSX_ARCHITECTURES=arm64 \
      -DST_SHELL_DIR=<an st-shell checkout of claude/silk-redesign> -DST_JUCE_DIR=../.st-deps/JUCE-9.0.5
cmake --build build

./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests                 # every suite
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests --list          # their names
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests --only engine,state
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests --snapshot shots [--shot 1B]
```

The snapshot run opens the real editor over the test guitar (tests/Guitar.h) and writes PNGs at 2x: `1A_pedals`, `1B_amp`,
`1C_cab`, `1F_eq`, `1G_effects` (every part glowing at 0.7, as the pictures), `2A_bar_states` (gate off, doubler on, bypassed,
4x), `2B_crossfade` (half way from the amp to the cab) and `art_card` (every part of the line kit). Put them next to
`docs/design` and look before you call a UI change done. The bar, the notch and the footer already match the pictures within
a pixel or two at 1100 x 700; keep it that way.

Install and validate the AU (the build doesn't copy it while `ST_COPY_AFTER_BUILD` is off):

```bash
cp -R "build/STGuitar_artefacts/Release/AU/ST Guitar.component" ~/Library/Audio/Plug-Ins/Components/
killall -9 AudioComponentRegistrar; auval -v aufx Stgr StAu
```

## The chain, part by part

`dsp/Engine.cpp` runs, per chunk of at most `kMaxChunk` (64) samples, with `EngineSettings` read from the parameters for that
chunk:

input gain → input meter → tuner (only while open) → **Gate** → *oversampled:* **pedals** in board order → **Amp** → *back* →
**Cab** (two sides) → **Room** (the cab's room sends) → pre analyser → **Eq** → post analyser → **Doubler** → **rack** in its order
(**Compressor**, **Delay**, **Reverb**) → NaN guard → output gain, bypass mix (dry delayed by the latency), tuner mute.

Every part is switched by a `PartSwitch` (Engine.h): a 5 ms fade when it is turned on or off, nothing called while it is off
(bit-exact), and `reset()` when it comes back. An order change fades that section out (3 ms), swaps, fades back in. You never
write switching or ordering code in a part.

Every part follows the same contract, and the header of each one says what its `.cpp` must do:

| Header | Owner | What the .cpp must do |
|---|---|---|
| `dsp/Gate.h` | build/fx | ST DN's algorithm: six stages with their own detectors, a learned noise profile (`getProfile` / `setProfile`), `history` and `getResponseDb` for the panel, `watch` while it is off. |
| `dsp/Pedals.h`, `dsp/Shifter.h` | main | Growl, Chug, Transpose, Bend, Thicken at the oversampled rate; the shared pitch shifter. |
| `dsp/Drive.h` | build/amp | The green Drive pedal at the oversampled rate: mid hump into soft clipping, tone, level. `latencySamples()` stays 0 or is reported. |
| `dsp/Amp.h` | build/amp | Tight, the red head, at the oversampled rate: High / Low input, cascaded stages, Bright, Crunch, tone stack, presence, resonance, master, power amp sag. The stub already fades to silence in standby; keep `getLamp()`. |
| `dsp/CabDesign.h` | build/cab | `magnitudeDb` (speaker, mic model, position, distance) for displays and tests, `design()` the impulse response. The stub designs an impulse at the arrival time. |
| `dsp/Cab.h` | build/cab | Two sides, each designed on a worker thread from its `MicParams` (or the file's impulse response from `setImpulseResponse`), zero-latency convolution, level, phase, constant-power pan, room sends; `sideRms` for the glow. |
| `dsp/Room.h` | build/cab | The shell's reverb as a small room, fed by the sends, added into the output. |
| `dsp/Eq.h` | build/fx | ST AG's port of ST EQ: eight bands, dynamics, spectral stage (then `latencySamples()` > 0; the engine re-times the chain when `setSpectral` is called). `bandDb` already works (the display can draw curves now). |
| `dsp/Doubler.h` | build/fx | ST AG's Widen, Doubled mode: a second take at `timeMs`, drifting, mono-safe. |
| `dsp/Rack.h` | build/fx | Compressor (`getGainReductionDb()` for the needle), Delay (time already resolved from Sync by the processor), Reverb (Room / Hall / Plate). |
| `dsp/Tuner.h` | build/fx | ST AG's tuner: note and cents, down to 55 Hz; it only listens. |

Rules for all of them: `prepare()` on the message thread (may allocate); `process()` on the audio thread, in place, two
channels, no allocation, no locks, no logging, no file I/O; `reset()` forgets state without allocating. Parameters come in the
`*Params` structs of `dsp/Settings.h` (plain values, already smoothed nowhere: smooth inside the part where it matters). A part
with latency reports it from `latencySamples()` (Drive and Amp at the oversampled rate); the engine adds it up in
`updateLatency()` and the processor tells the host. If you add latency, the "latency is what it says" test must still pass.

Oversampling (`os`: 1x / 2x / 4x) is the shell's `Oversampler`, all factors built in `prepare`. Changing it happens on the
message thread inside `suspendProcessing` (`StGuitarProcessor::applyPendingChanges`, 20 Hz timer): Drive and Amp are prepared
again at the new rate. Don't do anything at the oversampled rate outside Drive and Amp.

## State

- Parameters: `Source/Params.h` (ids, ranges, names) and `Params.cpp` (layout, texts). Every value a host can set is tested.
- The board and the rack: child `CHAIN` of `apvts.state`, properties `pedals = "drive"`, `rack = "comp,delay,reverb"`.
  `getBoard()` / `setBoard()` / `getRack()` / `setRack()` on the processor (one undo step each). The audio thread sees them
  through two atomics; `Engine::playingBoard()` / `playingRack()` say what plays right now.
- Impulse responses from files: child `IRS` with an `IR` per side (name, rate, base64 float samples, at most 1 s).
  `loadImpulseResponse (side, file)`, `setImpulseResponse`, `clearImpulseResponse`, `hasImpulseResponse`,
  `getImpulseResponseName`. The processor decodes them and hands them to `Cab::setImpulseResponse` on the message thread.
- Presets keep the whole state; `os` and `bypass` belong to the session (`getSessionParameters()`). Factory presets live in
  `FactoryPresets.cpp` (Heavy Rhythm and five more); a new instance plays Heavy Rhythm.
- Editor-only state is `uiState` through `ViewState` (`ui/ViewState.h`): the view (`view`, default Amp) and the EQ's chosen
  band (`eqBand`, default 3).

## Levels, meters, the analyser

All of these are lock-free and safe to read from the editor's frame callback:

```cpp
auto& engine = proc.getEngine();
float glow  = engine.level (Part::amp);          // 0 = at rest, a low tint (off or silent), ~0.7 at a normal level, 1 at full scale
float left  = engine.level (Part::cabLeft);      // also cabRight, drive, eq, comp, delay, reverb: stg::cabPart (side) etc.
float gr    = engine.comp.getGainReductionDb();  // <= 0
float lamp  = engine.amp.getLamp();              // standby fades it
auto  note  = engine.tuner.read();               // note -1 = nothing; engine.tunerOpen = true while the tuner is shown
auto  m     = proc.inputMeter.read();            // m.peak[ch], m.rms[ch]; proc.outputMeter likewise
int   n     = proc.postAnalyzer.pull (buffer, max); // what comes out of the EQ (the EQ display's analyser); preAnalyzer: into it
```

`Engine::levelOverride` (>= 0) makes every `level()` read that value: the snapshots use 0.7 so pictures don't depend on
timing. The colour layer of the line art is shown at `0.55 x level` (`LineArt::paint`), so pass the level straight in.

## A view

A view derives from `ViewBase` (`ui/ViewBase.h`). It gets the processor, its APVTS and the shared `ViewState`:

```cpp
class AmpView : public ViewBase
{
public:
    AmpView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::amp) {}
    void tick (double dt) override;        // once per frame while shown or fading: ease, read levels, repaint what changed
    void paint (juce::Graphics&) override;
};
// inside: proc.readSettings(), proc.readMic (side), apvts.getRawParameterValue (ids::ampGain), proc.param (ids::ampGain),
// view.view(), view.setView (View::cab), view.eqBand(), proc.undoManager
```

Views cover the window under the header (window y 44..668: `ViewBase::top`, `bottom`; the bar and the notch lie over the
top, free space starts at `ViewBase::freeTop` = 124). `fromMockup()` maps the pictures' numbers (their 1600 x 1018 frame) to
the view, so you can build art with the numbers in `docs/design/mockup/gtr/*.mjs` directly. The editor cross-fades views
(alpha) and calls `shown (true / false)` when one starts or stops showing. Controls use the shell's `ParameterControl`
gestures (double-click types a value, Cmd-click or Alt-click resets, Shift is fine, wheel nudges, right-click the menu): see
`FillSlider` in `ui/Bar.cpp` for a complete one.

## The line kit (`Source/art`)

`Contours.h`: signed distances (`sdRoundRect`, `sdCircle`, `smoothMin`), `Feature`s and `contours()`, the swirling lines of
the pictures. `Layers.h`: `LineArt`, the layers of one piece of hardware. `Kit.h`: the parts (`ampKnob` returning its bottom,
`led`, `miniToggle`, `jack`, `screw`, `grip`, `body`, `lineBox`, `lineSlider` with "Off" at the left, `caption`, `valueText`,
`fadingLine`, `fadingLineDown`, `field`) and path helpers (`arc`, `roundedBox`, `segment`, `circle`, `hexagon`, `polar`,
`knobAngle`).

Build once per size or value, never per frame; paint every frame:

```cpp
// in the view
art::LineArt knobArt;

void rebuild()                                               // when the value or the size changes
{
    knobArt.clear();
    knobArt.setColour (style::ampColour (AmpModel::tight));
    const float bottom = art::ampKnob (knobArt, 660, 873, 18, gain01);          // the pictures' numbers
    art::caption (knobArt, 660, bottom + 18, "Gain", style::ink (style::red(), level));
    art::field (knobArt, grille, [&] (float x, float y) { return art::sdRoundRect (x, y, grille, 14); },
                { art::Feature::circle ({ 660, 873 }, 22) });
    knobArt.setTransform (fromMockup());                     // from the pictures' units to this component
}

void paint (juce::Graphics& g) override
{
    knobArt.paint (g, proc.getEngine().level (Part::amp));   // low tint always, colour at 0.55 x level, lit things, text
}
```

`LineArt` renders four images per pixel scale the first time it is painted (under + lines at rest; halos + colour lines; lit
strokes over their blurred copy; top fills + text) and afterwards only composites them. Split what moves (a pointer, a value)
into its own small `LineArt` so the big drawing never renders again. `art::font (size)` sizes text as the pictures do (CSS
font size, in art units); `art::drawText` places text at a fractional baseline (SVG anchors).

## Adding a test suite

Any `tests/*.cpp` is compiled in. A suite registers itself:

```cpp
#include "Harness.h"
using namespace stg;

static test::Suite drive ("amp: the drive pedal clips softly", []
{
    auto p = test::prepared (48000.0);           // a processor ready to play (or construct the part directly)
    test::set (*p, ids::driveDrive, 8.0f);
    test::runGuitar (*p, 50);                    // the test guitar through the whole plug-in
    test::check (p->getEngine().level (Part::drive) > 0.3f, "the pedal glows");
});

namespace { test::Shot lit ("3A_drive_lit", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); }); }
```

`test::Shot` adds a snapshot (setup before the window opens, optional `afterOpen` with the editor, e.g.
`e.driveFramesManually(); e.stepFrame (0.05)`); `test::ViewShot` a picture of any component. Name your file after your branch
(`AmpTests.cpp`, `CabTests.cpp`, `FxTests.cpp`, `EqTests.cpp`, `AmpViewTests.cpp`, `ViewTests.cpp`).

## Rules that stay

- No other companies' names anywhere: code, comments, docs, tests, presets, commits. Mics are named by type and number
  ("Dynamic 57", "Ribbon 121"), amps and cabs by our own names ("Tight", "4x12 Modern").
- No hard-coded colours outside `ui/Style.*`; ask Style for a colour by what it is for. Fonts from `st::fonts` (`art::font`).
- Real-time safety on the audio thread, always (see above). Anything that reallocates happens on the message thread inside
  `suspendProcessing`.
- Menus with `st::showMenu`; animation with the editor's FrameClock (views get `tick (dt)`); repaint only what changed.
- Look at the snapshots next to the pictures before you say a view is done.

## What the foundation leaves as stubs

Gate, Drive, Amp (only standby), CabDesign (impulse at the arrival), Cab (mono sum, level, phase, pan, sends, no convolution),
Room, Eq (pass-through; `bandDb` works), Doubler, Compressor, Delay, Reverb, Tuner (reads nothing), the five views
(placeholders), AmpArt, PedalArt, RackArt (outlines), MicPanel (outline and the mic's name). The tuner in the footer only
opens and mutes until the tuner's view exists.
