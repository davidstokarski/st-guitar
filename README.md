# ST Guitar

A guitar amp in one window: pedals on a board, the amp head, its cab with two microphones, an EQ and a rack of effects.
Part of the ST family, built on [st-shell](https://github.com/davidstokarski/st-shell).

![ST Guitar](docs/screenshot.png)

**Download (macOS 11 or later, Apple Silicon + Intel):**
[ST-Guitar-macOS.zip](https://github.com/davidstokarski/st-guitar/releases/latest/download/ST-Guitar-macOS.zip).
Copy `ST Guitar.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `ST Guitar.component` to `~/Library/Audio/Plug-Ins/Components/`.
The same folders in `/Library`, for every user of the Mac, work too.
The builds are ad-hoc signed. If macOS blocks them, run
`sudo find /Library/Audio/Plug-Ins ~/Library/Audio/Plug-Ins -name "ST Guitar.*" -exec xattr -dr com.apple.quarantine {} +`.
It asks for your Mac password, which stays invisible while you type.

**Download (Windows, 64-bit):**
[ST-Guitar-Windows.zip](https://github.com/davidstokarski/st-guitar/releases/latest/download/ST-Guitar-Windows.zip).
On Windows (64-bit, VST3), extract the zip and run `Install.cmd`, or copy `ST Guitar.vst3` to
`C:\Program Files\Common Files\VST3\`. The builds aren't code-signed yet: if Windows warns you, choose More info, then Run anyway.

**Download (Linux, 64-bit):**
[ST-Guitar-Linux.tar.gz](https://github.com/davidstokarski/st-guitar/releases/latest/download/ST-Guitar-Linux.tar.gz).
On Linux (64-bit Intel / AMD, VST3; Ubuntu 22.04, Debian 12, Fedora 36 or newer), extract the archive and run `./install.sh`,
or copy `ST Guitar.vst3` to `~/.vst3/`.

## What is in it

- **Pedals**: Drive, Growl, Chug, Transpose, Thicken, Bend, Squeeze, Ember and Swirl, a slow phaser, in any order.
- **Amps**: Tight, Reaper, Chime, Glass and Storm, each with a cab of its own. Any head plays through any cab, two microphones out of five
  kinds in front of it, a room round it, or an impulse-response file on either side.
- **EQ**: eight bands with dynamics.
- **Rack**: Compressor, Chorus (Classic, Ensemble, Wide), Delay (Clean, Tape, Analog, Smear, Reverse) and Reverb (Room, Hall, Plate, Cloud,
  Spring, Shimmer). Delay and Reverb can duck under the playing; Cloud and Shimmer can hold a tail to play over.
- **In front and behind**: Input with a level helper, a Gate that learns the noise, a Doubler that plays the part a second time through a
  second amp, a tuner down to a low B, oversampling.
- **36 factory presets** in Rhythm, Clean, Lead and Ambient.

Gestures, as everywhere in the family: drag or use the wheel to change, hold Shift for fine steps with both, double-click to type a
value, Cmd-click (Ctrl-click on Windows and Linux) or Alt-click to reset, right-click for the menu. While a knob turns the pointer is
hidden; afterwards it is back where the drag began. Switches take a click, never the wheel.

In the EQ's display, double-click to add a band and drag its dot for frequency and gain (Alt holds to one axis). The wheel over a dot sets
Q, with Cmd the gain, with Alt the dynamic range, and over a cut its slope. Cmd-click takes the gain away, Alt-click switches the band off
and on, and **Shift-Cmd-click** (Shift-Ctrl-click on Windows and Linux) **inverts the gain**. Pedals and rack units are dragged to another
place, and a double-click on one switches it. **Delta** in the gate's panel plays only what the gate takes away: click to switch it, or
press and hold to listen until you let go. It ends when the panel closes.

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

Windows and Linux are built, tested and packaged on GitHub (`.github/workflows`). Release: `scripts/release.sh`, then the shell's
[RELEASING.md](https://github.com/davidstokarski/st-shell/blob/main/docs/RELEASING.md).

## License

Copyright © 2026 David Stokarski. ST Guitar is free software under the
[GNU Affero General Public License, version 3](LICENSE) (`AGPL-3.0-only`), and so is every version published before the
license was added. Use it, change it and share it: whoever gets a copy from you, changed or not, gets the same
license and the source code. There is no warranty.

The license does not cover the names "ST Guitar" and "Stokarski Studios" or the ST logo (its section 7e). Pass on unchanged
copies under them, but give a changed version a name and a logo of its own.

Built on [ST Shell](https://github.com/davidstokarski/st-shell) and [JUCE](https://juce.com) (both AGPL-3.0). All licenses of
parts by others:
[THIRD-PARTY-LICENSES.txt](https://github.com/davidstokarski/st-shell/blob/main/resources/licenses/THIRD-PARTY-LICENSES.txt).
