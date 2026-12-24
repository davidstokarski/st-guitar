# ST Guitar

A guitar amp in one window: pedals on a board, the amp head, its cab with two microphones, an EQ and a rack of effects.
Part of the ST family, built on [st-shell](https://github.com/davidstokarski/st-shell).

- **Pedals**: Drive, Growl, Chug, Transpose, Thicken, Bend, Squeeze, Ember and Swirl, a slow phaser, in any order.
- **Amps**: Tight, Reaper, Chime, Glass and Storm, each with a cab of its own. Any head plays through any cab, two microphones out of five
  kinds in front of it, a room round it, or an impulse-response file on either side.
- **EQ**: eight bands with dynamics.
- **Rack**: Compressor, Chorus (Classic, Ensemble, Wide), Delay (Clean, Tape, Analog, Smear, Reverse) and Reverb (Room, Hall, Plate, Cloud,
  Spring, Shimmer). Delay and Reverb can duck under the playing; Cloud and Shimmer can hold a tail to play over.
- **In front and behind**: Input with a level helper, a Gate that learns the noise, a Doubler that plays the part a second time through a
  second amp, a tuner down to a low B, oversampling.
- **35 factory presets** in Rhythm, Clean, Lead and Ambient.

What it is and how it is built: [docs/SPEC.md](docs/SPEC.md); how the parts fit together:
[docs/FOUNDATION.md](docs/FOUNDATION.md).

## Build, test, install (macOS, Apple silicon)

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTGUITAR_BUILD_TESTS=ON -DST_COPY_AFTER_BUILD=OFF -DCMAKE_OSX_ARCHITECTURES=arm64 -DST_JUCE_DIR=../.st-deps/JUCE-9.0.5
cmake --build build
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests
```

- `--snapshot <dir>` renders every view and state at 2x (compare with `docs/design`).
- `STG_RENDER_DIR=<dir> ... --only "plug-in: listening"` renders every factory preset through the whole plug-in;
  `--only "amp: listening"` the pedal and amp alone.
- Install: copy `build/STGuitar_artefacts/Release/AU/ST Guitar.component` to `~/Library/Audio/Plug-Ins/Components` and
  `VST3/ST Guitar.vst3` to `~/Library/Audio/Plug-Ins/VST3`; then `auval -v aufx Stgr StAu`.
