# ST Guitar — guide for agents

ST Guitar is the guitar amp plug-in of the ST family: pedals, an amp head, its cab with two microphones, an EQ and a rack of
effects, each in its own view. Built on the shared module in `../st-shell` (https://github.com/davidstokarski/st-shell).

It builds against st-shell's **main**: a checkout next to this one (`../st-shell`) is used as it is, otherwise it is fetched.
`-DST_SHELL_DIR=<path>` names another one. A shell without the newest thing that ST Guitar needs of it (CMakeLists.txt) stops the
configuration with a message.

Read first: [docs/SPEC.md](docs/SPEC.md) (what is built, the parameters, the state, where things are, the rules),
[docs/FOUNDATION.md](docs/FOUNDATION.md) (how the parts fit together, how to add one), the pictures in `docs/design` and their sources in `docs/design/mockup`, then the shell's `CLAUDE.md`, `docs/DESIGN.md` ("Silk style") and
`docs/ARCHITECTURE.md`. ST AG (`../st-ag`) is the closest relative: its EQ port, effects, tuner, mic design and test harness are
the starting points named in the spec.

- Parameter IDs, ranges and the order of choices in `Source/Params.*` are permanent; `tests/FrozenParameters.h` holds them, and
  only ever grows. Choices that may still get entries (amps, cabs, mics, kinds of reverb, delay, chorus) are a `GrowingChoice`:
  16 steps for the host, so one more entry moves nobody's automation.
- `Source/dsp/Settings.h` is what the engine is told, `Source/dsp/Engine.*` the chain; each part's header is its contract.
- A parameter added later whose default changes the sound of old sessions gets a line in `StGuitarProcessor::fillIn`.
- Hosts save, restore and reset on any thread, and prepare with their callback lock held: with `configLock` held never ask for that one.
  A part gets new buffers only through the engine's hand-over (`askForChange`, `change`), never by suspending the processor.
- Never mention other companies' products, presets or artwork, in code, comments, docs, tests or commits. Microphones: type and
  number only.

Build and verify:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTGUITAR_BUILD_TESTS=ON -DST_COPY_AFTER_BUILD=OFF -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build --target StGuitarPluginTests
```

- `StGuitarPluginTests [--list] [--only a,b]`; `--snapshot <dir>` renders the window states at 2x, to compare with `docs/design`.
- Windows and Linux are built and tested on GitHub with each push (`.github/workflows`, the shell's `docs/WINDOWS.md` and `docs/LINUX.md`):
  look at the runs' `test-results`. What those compilers reject and this Mac's doesn't: SPEC.md, "Verify".
- Release: `scripts/release.sh` (macOS) and the shell's `docs/RELEASING.md`, only when asked to. The version is `project(... VERSION)`.
- `auval -v aufx Stgr StAu`. Plug-in code `Stgr`, bundle id `com.staudio.stguitar`: permanent.
