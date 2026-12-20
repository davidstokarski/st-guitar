# ST Guitar — guide for agents

ST Guitar is the guitar amp plug-in of the ST family: pedals, an amp head, its cab with two microphones, an EQ and a rack of
effects, each in its own view. Built on the shared module in `../st-shell` (https://github.com/davidstokarski/st-shell).

**It needs st-shell's branch `claude/silk-redesign` (the silk style) until that is merged into main.** Pass
`-DST_SHELL_DIR=<a checkout of that branch>`.

Read first: [docs/SPEC.md](docs/SPEC.md) (what is built, the parameters, who owns which files, the rules), the pictures in
`docs/design` and their sources in `docs/design/mockup`, then the shell's `CLAUDE.md`, `docs/DESIGN.md` ("Silk style") and
`docs/ARCHITECTURE.md`. ST AG (`../st-ag`) is the closest relative: its EQ port, effects, tuner, mic design and test harness are
the starting points named in the spec.

- Parameter IDs, ranges and the order of choices in `Source/Params.*` are permanent.
- `Source/dsp/Settings.h` is what the engine is told, `Source/dsp/Engine.*` the chain; each part's header is its contract.
- Never mention other companies' products, presets or artwork, in code, comments, docs, tests or commits. Microphones: type and
  number only.

Build and verify:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSTGUITAR_BUILD_TESTS=ON -DST_COPY_AFTER_BUILD=OFF -DCMAKE_OSX_ARCHITECTURES=arm64 -DST_SHELL_DIR=<silk checkout>
cmake --build build --target StGuitarPluginTests
```

- `StGuitarPluginTests [--list] [--only a,b]`; `--snapshot <dir>` renders the window states at 2x, to compare with `docs/design`.
- `auval -v aufx Stgr StAu`. Plug-in code `Stgr`, bundle id `com.staudio.stguitar`: permanent.
