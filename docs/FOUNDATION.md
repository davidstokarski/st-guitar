# ST Guitar: how the parts fit together

What every part builds on: the engine that runs the chain, the processor (state, presets, the host), the window (header, bar,
notch, footer, views that fade into each other), the line kit the hardware is drawn with, and the tests. Each part lives in its own
files (see "Where things are" in [SPEC.md](SPEC.md)) and is used through its header, which is its contract.

Read [SPEC.md](SPEC.md) for what the plug-in is and st-shell's `CLAUDE.md` and `docs/` for the family's rules. The pictures are in [design/](design) (`1A` pedals, `1B` amp, `1C`-`1E` cab, `1F` EQ, `1G` effects); their
sources, with every number, in [design/mockup/gtr](design/mockup/gtr).

## Build and test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTGUITAR_BUILD_TESTS=ON \
      -DST_COPY_AFTER_BUILD=OFF -DCMAKE_OSX_ARCHITECTURES=arm64 -DST_JUCE_DIR=../.st-deps/JUCE-9.0.5
cmake --build build

./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests                 # every suite
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests --list          # their names
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests --only engine,state
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests --snapshot shots [--shot 1B]
```

The snapshot run opens the real editor over the test guitar (tests/Guitar.h) and writes PNGs at 2x: `1A_pedals`, `1B_amp`,
`1C_cab`, `1F_eq`, `1G_effects` (every part glowing at 0.7, as the pictures), then every state worth a look: open panels, menus, each
kind of delay and reverb, the tuner, `art_card` (every part of the line kit). Put them next to `docs/design` and look before you call a
UI change done; where the plug-in differs from the pictures on purpose, SPEC.md says so.

Install and validate the AU (the build doesn't copy it while `ST_COPY_AFTER_BUILD` is off):

```bash
cp -R "build/STGuitar_artefacts/Release/AU/ST Guitar.component" ~/Library/Audio/Plug-Ins/Components/
killall -9 AudioComponentRegistrar; auval -v aufx Stgr StAu
```

## The chain, part by part

`dsp/Engine.cpp` runs, per chunk of at most `kMaxChunk` (64) samples, with `EngineSettings` read from the parameters for that
chunk:

**InputSide** → input gain → input meter → tuner (only while open) → **Gate** → *Listener* (how much the guitar is played, for Duck) →
**Doubler** `split` (two takes) → *oversampled:* **pedals** in board order → **Amp** → *back* → **Cab** (two sides) → **Doubler** `place` →
**Room** (the cab's room sends) → pre analyser → **Eq** → post analyser → **rack** in its order (**Compressor**, **Chorus**, **Delay**,
**Reverb**) → NaN guard → output gain, tuner mute, the standalone app's **Ceiling**, bypass mix (dry delayed by the latency).

Every part is switched by a `PartSwitch` (Engine.h): a 5 ms fade when it is turned on or off, nothing called while it is off
(bit-exact), and `reset()` when it comes back. An order change fades that section out (3 ms), swaps, fades back in. You never
write switching or ordering code in a part.

| Header | What it promises |
|---|---|
| `dsp/Channels.h` | which side of a stereo input plays; `circuit::Twins` tells a part that its channels are the same, so that it works out one |
| `dsp/Gate.h` | the gate, its learned noise (`getProfile` / `setProfile`), what its panel shows, `watch` while it is off |
| `dsp/Doubler.h` | `split` in front of the pedals, `place` behind the cab, `getLook()` for its panel |
| `dsp/Pedals.h`, `Drive.h`, `SoftDrive.h`, `Phaser.h`, `Shifter.h`, `TapTools.h` | the pedals at the oversampled rate, the shared pitch shifter, what reads a guitar from a short delay line |
| `dsp/Amps.h`, `HeadKit.h`, `AmpBlocks.h` | the head that plays and the crossfade to another; what the heads share (tube stages, standby, lamp) |
| `dsp/CabDesign.h`, `Cab.h`, `CabFile.h` | the design of a side's response on a worker, zero-latency convolution, level, phase, pan, room sends; impulse-response files |
| `dsp/Room.h` | the room round the cab, fed by the sends |
| `dsp/Eq.h` | eight bands, dynamics, spectral stage (then `latencySamples()` > 0) |
| `dsp/Rack.h` | the units; `RackTools.h`, `DelayTypes.h`, `Cloud.h`, `OctaveUp.h`, `SpringTank.h`, `ReverbTools.h` are what they are made of |
| `dsp/Ducker.h` | `Listener` hears the guitar, `Ducker` turns an effect down by it |
| `dsp/Tuner.h` | what it hears; it only listens |
| `dsp/Shared.h` | tables and transforms every instance shares |

Rules for all of them: `prepare()` on the message thread (may allocate); `process()` on the audio thread, in place, two
channels, no allocation, no locks, no logging, no file I/O; `reset()` forgets state without allocating, and what moves by itself
starts again, so a bounce repeats. Parameters come in the `*Params` structs of `dsp/Settings.h` (plain values, smoothed nowhere: smooth
inside the part where it matters). A part with latency reports it from `latencySamples()`; the engine adds it up in `updateLatency()`
and the processor tells the host. If you add latency, the "latency is what it says" test must still pass.

**Oversampling** (`os`: 1x / 2x / 4x) is the shell's `Oversampler`, all factors built in `prepare`. Don't do anything at the
oversampled rate outside the pedals and the amp. Changing it, or setting a used EQ band to or from Spectral, gives that part of the chain
new buffers and another latency while the rest plays on: the message thread sees `needsChange` and calls `askForChange`, the audio thread
fades the part out and lets go of it (`isFreeToChange`), the message thread makes it anew and gives it back (`change`). `takeBackChange`
is for a change nobody wants any more, before it has begun. `StGuitarProcessor::applyPendingChanges` does all that on a timer; the turns
are described in `Engine.h`. Never suspend the processor for it.

**Adding an amp, a cab, a pedal, a unit or a kind of effect**: a new entry at the end of its list in `Params.h` / `Settings.h`, its
settings in `Settings.h`, its frozen parameters in `tests/FrozenParameters.h`, its picture in `docs`, and a line in
`StGuitarProcessor::fillIn` if old sessions would sound different. The stress test takes amps, effects, pedals and units from their
lists, so new ones come along by themselves.

## State

- Parameters: `Source/Params.h` (ids, ranges, names) and `Params.cpp` (layout, texts). Every value a host can set is tested.
- The board and the rack: child `CHAIN` of `apvts.state`, properties `pedals = "drive"`, `rack = "comp,delay,reverb"`.
  `getBoard()` / `setBoard()` / `getRack()` / `setRack()` on the processor (one undo step each). The audio thread sees them
  through two atomics; `Engine::playingBoard()` / `playingRack()` say what plays right now.
- Impulse responses from files: child `IRS` with an `IR` per side (name, rate, base64 float samples, at most 1 s).
  `loadImpulseResponse (side, file)`, `setImpulseResponse`, `clearImpulseResponse`, `hasImpulseResponse`,
  `getImpulseResponseName`. The processor decodes them and hands them to `Cab::setImpulseResponse`.
- Presets keep the whole state except what is the session's own (`getSessionParameters()`). Factory presets live in
  `FactoryPresets.cpp`; a new instance plays Just the Amp.
- Editor-only state is `uiState` through `ViewState` (`ui/ViewState.h`): the view (`view`, default Amp), the EQ's chosen
  band (`eqBand`, default 3) and the rest SPEC.md lists under "State".
- `apvts.state` and `uiState` belong to the message thread. Hosts call `getStateInformation`, `setStateInformation`, `reset` and
  `releaseResources` on any thread; what the sound needs from a session has arrived before `setStateInformation` returns.

## Levels, meters, the analyser

All of these are lock-free and safe to read from the editor's frame callback:

```cpp
auto& engine = proc.getEngine();
float glow  = engine.level (Part::amp);          // 0 = at rest, a low tint (off or silent), ~0.7 at a normal level, 1 at full scale
float left  = engine.level (Part::cabLeft);      // stg::cabPart (side); every pedal and unit has a Part of its own
float gr    = engine.comp.getGainReductionDb();  // <= 0
float lamp  = engine.amp.getLamp();              // standby fades it
auto  heard = engine.tuner.read();               // hz (0 = nothing) and level in dBFS; engine.tunerOpen = true while the tuner is shown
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
(alpha) and calls `shown (true / false)` when one starts or stops showing. A view also says what Esc closes (`cancelDrag`, `closeTopmost`),
and `release()` lets go of its pictures when nobody has looked at it for a while; they are drawn again when it is painted.

A control of a parameter derives from `stg::ParameterControl` (`ui/ParameterControl.h`), which brings the gestures, the typed value, the
menu and what a screen reader says. A drag that turns a value goes through its `beginDrag`, `moveDrag` and
`endDrag`. Its `mouseWheelMove` calls the one that suits it: `wheelTurns` (something that goes along its travel), `wheelSteps` (a list). A switch takes clicks only. Every gesture must end (`endChangeGesture`), or undo doesn't have it. A part that is no
parameter's control but can be pressed or read is a `SpokenPart`. What changes the board, the rack, a file or several parameters at once
starts with `proc.beginUndoStep (name)`.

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
font size, in art units); `art::drawText` places text at a fractional baseline (SVG anchors). Contour lines flow round every caption
(`hw::roundCaption`); a caption the lines run through is a bug.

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
`e.driveFramesManually(); e.stepFrame (0.05)`); `test::ViewShot` a picture of any component. How to measure time, what the test guitar
plays and the switches for a thread sanitizer: SPEC.md, "Verify". A new parameter gets its line in `FrozenParameters.h`.

## Rules that stay

- No other companies' names anywhere: code, comments, docs, tests, presets, commits. Mics are named by type and number
  ("Dynamic 57", "Ribbon 121"), amps and cabs by our own names ("Tight", "4x12 Modern").
- No hard-coded colours outside `ui/Style.*`; ask Style for a colour by what it is for. Fonts from `st::fonts` (`art::font`).
- Real-time safety on the audio thread, always (see above). Anything that reallocates happens on the message thread, on a part the
  audio thread has let go of.
- Menus with `st::showMenu`; animation with the editor's FrameClock (views get `tick (dt)`); repaint only what changed.
- Look at the snapshots next to the pictures before you say a view is done, and listen before you say a sound is.
