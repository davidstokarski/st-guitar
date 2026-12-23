# ST Guitar

A guitar amp in one window: pedals on a board, the amp head, its cab with two microphones, an EQ and a rack of effects.
Part of the ST family, built on [st-shell](https://github.com/davidstokarski/st-shell) (branch `claude/silk-redesign`).

First version: eight pedals (Drive, Growl, Chug, Transpose, Thicken, Bend, Squeeze, Ember), the Tight, Reaper, Chime, Glass and Storm amps, a
matching cab for each (or an impulse-response file per side) with five microphones and a room, the EQ, a compressor, delay and reverb, and the global
Input, Gate, Doubler and Output, tuner and oversampling. What it is and how it is built: [docs/SPEC.md](docs/SPEC.md); the
part interfaces: [docs/FOUNDATION.md](docs/FOUNDATION.md).

## Build, test, install (macOS, Apple silicon)

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTGUITAR_BUILD_TESTS=ON -DST_COPY_AFTER_BUILD=OFF -DCMAKE_OSX_ARCHITECTURES=arm64 -DST_SHELL_DIR=<silk checkout of st-shell> -DST_JUCE_DIR=../.st-deps/JUCE-9.0.5
cmake --build build
./build/tests/StGuitarPluginTests_artefacts/Release/StGuitarPluginTests
```

- `--snapshot <dir>` renders every view and state at 2x (compare with `docs/design`).
- `STG_RENDER_DIR=<dir> ... --only "plug-in: listening"` renders every factory preset through the whole plug-in;
  `--only "amp: listening"` the pedal and amp alone.
- Install: copy `build/STGuitar_artefacts/Release/AU/ST Guitar.component` to `~/Library/Audio/Plug-Ins/Components` and
  `VST3/ST Guitar.vst3` to `~/Library/Audio/Plug-Ins/VST3`; then `auval -v aufx Stgr StAu`.
