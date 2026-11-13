# Murmur dev loop: from edited C to hearing it

Status: 2026-11-13.

## Verified so far (headless, node + the same fm1_web.wasm the page uses; tools/listen.mjs)
| Package | Input | Result |
|---|---|---|
| Felucca 1.8.2 (Hub) | MIDI note + C4 key | PASS, 5.1x real time, sound 6/6 s |
| AISLING 1.4 (Hub, generative) | none | PASS, 6x, plays by itself from second 3 |
| x0x 1.2.2 (Hub) | 4 steps + PLAY | PASS, sound 7/8 s (silent with an empty pattern, as expected) |
| M-VAVE V15 `vendor/fm1_open/sdk/firmware/FM-1_015.fwsc` | MIDI ch 2 + C4 | PASS, 3.7x, sound 5/8 s |
Not verified by the agent: the page in Safari and serve.py over HTTP (this agent can't open listening
sockets). Mark's first double-click is the live test.

## The pieces we have
- **Full-chip emulator** (emulator/site, Joakim Eriksson's fm1-emu 0.4.0, prebuilt wasm). It runs the
  real firmware binary: a JieLi **.fwsc** update package, exactly what goes on the FM-1. Highest
  fidelity (real CPU timing model, real screen driver, the firmware's real DSP code).
- **serve.py**: any .fwsc dropped in `emulator/my-firmware/` appears at the top of the page's list
  as `my-<name>-<sha8>`; `/?fw=my-murmur` always redirects to the newest `murmur.fwsc`.
- **tools/listen.mjs** (headless, node): boots a package, plays an input script, writes a WAV file
  and screenshots, and reports loudness per second. Runs ~10-40x faster than real time, no browser.

## Routes compared
| | (a) real .fwsc in the full-chip emulator | (b) fm1_open WASI web preview | (c) other helpers |
|---|---|---|---|
| What runs | The compiled firmware itself | Our app's C compiled to WebAssembly against a fake "board" layer | fm1-dock modules; input scripts |
| Fidelity | Highest: same bytes as on the FM-1 | Logic and sound math only; no real CPU timing, chip DSP or LCD driver | n/a |
| Build needs | JieLi toolchain: Windows 2.5.3 (fm1_open), or JieLi's Linux toolchain in Docker Desktop on the Mac (community route) -> .fwsc | WASI SDK 27 for macOS (arm64 build on GitHub, reachable) | — |
| Edit-to-hear time | Minutes (build on Windows, copy .fwsc over) | Seconds, on the Mac | — |
| Catches | Timing, CPU load, memory, hardware quirks | Musical logic bugs, UI flow | — |

### (a) Full-chip emulator with a real .fwsc
1. Build Murmur -> `murmur.fwsc`. Either the fm1_open kit on Windows (JieLi 2.5.3), or the community way on
   this Mac: JieLi's Linux toolchain (pkgman.jieliapp.com, not allowed yet) inside Docker Desktop
   (linux/amd64), as Felucca, x0x, Dinghy and fm1-base do (research/_parts/build-methods.md). Or CI:
   zvenson/fm1-build's GitHub Actions workflow builds on ubuntu and publishes the .fwsc.
   Open question: whether fm1-emu runs an fm1_open V14 build. Likely (it runs V15, the kit's base, with
   both cores) but no V14 package is published where we can reach it; test with the first build.
2. Copy it to `emulator/my-firmware/murmur.fwsc` (a shared Box/iCloud folder or a GitHub Actions
   artifact from a Windows runner works too).
3. Reload Safari (or double-click Start Emulator): it plays the new build.
4. Automated listening test: `node emulator/tools/listen.mjs emulator/my-firmware/murmur.fwsc --seconds 20
   --script emulator/my-firmware/hold-c4.txt --out /tmp/murmur-run` -> WAV + screenshots + a pass/fail line.

### (b) fm1_open WASI web preview
The official kit's `tools/Build-Web.ps1 -LocalPreview` compiles the app's C sources to WebAssembly with the
WASI SDK and serves `web/`. Fast iteration on the Mac would need the WASI SDK (a GitHub release download
from github.com/WebAssembly/wasi-sdk, which is an allowed domain) and a Mac version of that PowerShell
script (a small shell script calling the same clang command). Good for "does the generative logic make
nice notes", not for "will it run on the FM-1".

### (c) Others
- **Input scripts** (`&script=` on the page, or `--script` for listen.mjs): FM1_BENCH_KEYS syntax, comma-separated,
  times in ms from boot: `1000:m903c64` (MIDI note on C4 into the DIN jack), `2000:m803c00` (note off),
  `1000:PLAY` / `1100:PLAY^` (press/release a button by name: OCTDN OCTUP FX SCL ENV LFO EDIT GLO HOME SAVE
  ARP SEQ PLAY REC, or notes C4, F#3), `1500:e0:3` (turn encoder 0 three clicks), `500:pot:900` (MASTER).
  On the page the script must be served by the same server, e.g.
  `http://127.0.0.1:8642/?fw=my-murmur&script=/my-firmware/hold-c4.txt`.
- **&flash=PATH**: preloads saved flash sectors (records of a u32 little-endian offset + 4096 bytes), e.g. a
  known patch/settings state for repeatable tests.
- **fm1-live** (native macOS app from github.com/joakimeriksson/fm1-emu/releases): runs a .fwsc at the full
  240 MHz with `--shot`/WAV output; useful for long soak tests. Not downloaded yet.
- **fm1-dock** modules: Joakim's dock firmware loads "modules"; its catalog uses the same &flash/&script
  try-out. Only relevant if Murmur ships as a dock module instead of a whole firmware.

## Recommendation
Use **(a) as the truth, (b) for speed**, with the (a) build done the community way (Docker on the Mac or the
fm1-build GitHub workflow), so no Windows machine is needed: write Murmur's note engine as plain C with no hardware calls, so the
same file compiles in both. Day to day, tune the generative logic in the fast route (b) on the Mac. Every
time a .fwsc is built on Windows (or by a Windows CI runner), drop it in `my-firmware/` and run the
listen.mjs test plus a play in Safari. Nothing ships without passing (a). Until pkgman.jieliapp.com is
allowed (or a Windows/CI build exists), (b) is the only way to hear Murmur.

## Hook for the UI designer (ui/)
Three ways a custom, colorful page can show the emulator:
1. **iframe with `&embed=1`** (simplest): `<iframe src="http://127.0.0.1:8642/?fw=my-murmur&embed=1"
   allow="autoplay; midi">`. Shows only the synth and its controls. Put the ui/ page in
   `emulator/site/ui/` (or have serve.py serve `ui/` at `/ui/`) so it's the **same origin**: then
   - with `&script=`/`&flash=` the emulator posts `{source:"fm1-emu", type:"tryout", state}` to the parent
     (`loading`, `booting`, `playing`, `start`, `error`);
   - the parent can reach into the frame directly (`frame.contentWindow`, same origin) or main.js could be
     given a few lines to post the LCD/LED frames and status to the parent.
2. **Reuse the engine without Joakim's page**: load `fm1_web.wasm` + `worklet.js` in our own page. Post
   `{type:"boot", seq, wasm, package, mhz, jit:true}` to an `AudioWorkletNode(ac,"fm1")`; it sends back
   `{type:"frame", lcd (240x240 RGB565), leds (41 floats), ms, ...}` about 30x a second, and takes
   `{type:"key", id, down}`, `{type:"enc", enc, clicks}`, `{type:"pot", value}`, `{type:"midi", bytes}`.
   Our page then draws its own screen and panel in any style. This is the route for a fully custom look.
3. A canvas overlay on top of the iframe (decorations only).
Keep a copy of any changed file outside `site/` (e.g. `emulator/overrides/`) so a site refresh doesn't lose it.

## Refreshing the emulator to a newer version
Copy `vendor/fm1-emu/web/*` (as in its web/build.sh) into `emulator/site/` and download the matching
`fm1_web.wasm` from https://joakimeriksson.github.io/fm1-emu/fm1_web.wasm (or build it with Rust: not installed).

## Script encoder numbers (checked 13 Nov 2026, vendor/fm1-emu crates/fm1-live/src/panel.rs)
`eN:clicks` uses the matrix number, not the panel order: **SELECT e0, ALGORITHM e1, KNOB1 e2, KNOB2 e3, KNOB3 e4,
KNOB4 e5, PRESETS e6**.
