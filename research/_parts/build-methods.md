# Build methods (notes)

## Repo scan (55 cloned repos)
```
ASS-ID_FM1 | wf:release.yml,web.yml, | build.sh, | 
Arcturus-S6 | wf:fm1.yml,release.yml, | build.sh, | 
CoralFlower | wf:check.yml,pages.yml,release.yml, | build.sh, | 
Dark-1 | wf: | BUILDING.md,build.sh, | mac
FM-1-Unholy-Union-generative-drone-firmware | wf: | BUILDING.md,build.sh, | 
FM1-Animatek | wf: |  | 
FM1-Mighty-Arp | wf:release.yml, | BUILDING.md,build.sh, | mac
Felucca | wf: | BUILDING.md,build.sh, | mac
MODELAR | wf:release.yml, | build.sh, | 
Manifold | wf: | fm1.toml, | 
OSR-1 | wf:build.yml, | fm1.toml, | 
Ombak | wf:pages.yml, | BUILDING.md,build.sh, | 
PERF-1 | wf: | BUILDING.md,build.sh, | mac
SATIE-1 | wf:release.yml, | BUILDING.md,build.sh, | mac
bunker-evolved | wf: |  | 
clatter-pocket | wf:deploy-pages.yml, | BUILDING.md,Makefile, | mac
deepfield | wf:release.yml, | build.sh, | 
dinghy | wf:release.yml, | build.sh, | 
drift-fm1 | wf: | BUILDING.md,build.sh, | 
elixir | wf:release.yml, | build.sh, | 
fm1-HYP1 | wf:firmware.yml, | BUILDING.md,build.sh, | mac
fm1-aisling | wf: | BUILDING.md,build.sh, | mac
fm1-amb | wf:release.yml, | BUILDING.md,build.sh, | mac
fm1-berlinan | wf: | BUILDING.md,build.sh, | mac
fm1-build | wf:build.yml, |  | 
fm1-ctl | wf:release.yml, | BUILDING.md,build.sh, | mac
fm1-dock | wf:pages.yml,release.yml, | build.sh, | 
fm1-dub | wf: | BUILDING.md,build.sh, | mac
fm1-loom | wf:release.yml, | BUILDING.md,build.sh, | mac
fm1-min1 | wf: | BUILDING.md,build.sh, | mac
fm1-nachtfahrt | wf: | BUILDING.md,build.sh, | mac
fm1-x0x-rmx | wf: | BUILDING.md,build.sh, | mac
fm1-x0x | wf:release.yml, | BUILDING.md,build.sh, | mac
frasil | wf: | build.sh, | 
grimm | wf: | build.sh, | 
hortator | wf: | BUILDING.md,build.sh, | mac
jam-playground | wf:firmware.yml,release.yml, | BUILDING.md,build.sh, | mac
karma-fm1 | wf: | BUILDING.md,build.sh, | mac
kitten-rack | wf:firmware.yml,kitten-dev.yml,kitten-release-edit.yml,kitten-release.yml,rack-pages.yml,web.yml, |  | 
makohai | wf:firmware.yml, | build.sh, | 
maku | wf:emulator.yml, | BUILDING.md,build.sh, | mac
morpheus-fm1 | wf:build.yml,claude-fix.yml,claude-triage.yml,labels.yml, | build.sh, | 
mutable-dreams | wf: | BUILDING.md, | mac
nauclerus | wf: | BUILDING.md,build.sh, | mac
niagara-drift | wf:claude-code-review.yml,claude.yml,same-samples.yml,tests.yml, | BUILDING.md,build.sh, | mac
paperlagoon | wf:release.yml, | build.sh, | 
patchwerk | wf: | BUILDING.md,build.sh, | mac
pocketband | wf: | BUILDING.md,build.sh, | 
sill | wf:firmware.yml, | BUILDING.md,build.sh, | mac
sloop-fm1 | wf: | BUILDING.md,build.sh, | mac
tack | wf:build.yml,release.yml, |  | 
tessera | wf:beta.yml,daisy-build.yml,docs-images.yml,nightly.yml,release.yml,sim-release.yml,size-check.yml, | BUILDING.md,build.sh, | mac
tonitor | wf: | build.sh, | 
tuna | wf:firmware.yml, | BUILDING.md,build.sh, | mac
zen-1 | wf: | BUILDING.md,build.sh, | mac
```
(columns: repo | GitHub Actions workflow files | build files at top level | "mac" = README/BUILDING/docs mention macOS/Homebrew)

## Findings so far
- **Toolchain:** everyone uses **JieLi's own Linux toolchain** (clang 4.0.1 targeting the chip's `pi32v2` core), downloaded from `pkgman.jieliapp.com` (`curl https://pkgman.jieliapp.com/s/linux-toolchain | tar -xJ -C ~/.jieli`, usually wrapped as `tools/get_toolchain.sh`), plus Python 3 + Pillow (image/font conversion and `.fwsc` packaging), plus three files from the **JieLi AC79 SDK** (`gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK`, tag `AC79NN_SDK_V1.2.1_2023-12-13`: `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin`).
- **macOS:** the toolchain is Linux x86-64 only, so Mac builders run it in **Docker Desktop** (`linux/amd64 debian:bookworm-slim`, Rosetta on Apple silicon). ~30 of the 55 repos' BUILDING.md/README describe the macOS route (AMB-1 family, x0x, Felucca, SLOOP, Tessera, Zen-1, PERF-1, ...). Several also build a **host simulator** natively on macOS (Manifold via fm1-base `tools/build.py --host`; Nachtfahrt/AMB `host/`).
- **CI:** about half have GitHub Actions. The standard is **zvenson/fm1-build**: one shared reusable workflow (`uses: zvenson/fm1-build/.github/workflows/build.yml@v1`) on `ubuntu-24.04` that installs Pillow + the JieLi toolchain + optionally the AC79 SDK, runs *your* build/test command, signs a build attestation (`actions/attest-build-provenance`) and publishes the release. The Hub shows a **"Built from source"** badge only for packages attested by this workflow at a reviewed tag (v1). Dinghy and AMB-1 use it or an equivalent. Some repos also have Pages workflows (web editors/emulators) and even Claude Code review/triage workflows (niagara-drift, morpheus-fm1).

## Dinghy (zvenson/dinghy) - GPL-3.0, v0.5: THE starter template
- "The smallest firmware for the FM-1 to build your own on": a 4-voice sine (`firmware/src/dinghy.c`, ~300 lines: `app_audio()` fills a stereo buffer, `app_main()` draws the screen and reads keys) on top of a finished platform (`firmware/src/platform.c` + `hal/`, ~3,200 lines total) taken from **Felucca** as SLOOP/sloopDX/OberVave carry it.
- Gives: update path that always works (Hub, web installers, `tools/fm1_install.py`), **USB rescue** (hold OCT- at power-on; auto after two boot crashes), MIDI USB + TRS with clock in one queue (`midi_get()`/`midi_send()`), USB audio 16-bit stereo 44.1/48 kHz, panel by name (27 keys, 14 buttons, 7 encoders, MASTER, LEDs: `BTN_PLAY`, `ENC_KNOB1`...), 240x240 screen (text in two sizes, rects, lines, pixels), flash storage (`settings_*` 4 KB, 8 x 4 KB blobs, 8 x 16 KB slots, CRC), screen DMA that never blocks audio/input (`LCD_IDLE`), update screen, crash screen with PC, SMK-37 build (`./build.sh --board smk37`).
- **Host mode** (`tests/run_host.sh`): same `dinghy.c` on the computer, sound to WAV, screen to PNGs, scripted keys/knobs/MIDI. Tests `tests/run_tests.sh`. **Build-time safety checks**: fails on 64-bit division, calls into chip ROM, too much RAM, registers touched outside `hal/` (docs/RULES.md explains each). API in docs/API.md.
- It is a GitHub **template repo** ("Use this template"). Setup: `pip3 install Pillow mido python-rtmidi`, `tools/get_toolchain.sh`, clone AC79 SDK; "On macOS the build runs the toolchain in a linux/amd64 Docker container by itself (have Docker running)". Then `./build.sh` -> `build/dinghy.fwsc`, `python3 tools/fm1_install.py build/dinghy.fwsc`.
- CI: `.github/workflows/release.yml` on tag: toolchain, SDK, tests, build, attestation, GitHub release.
- Used as base by (Hub `base`): Arctic Scream, Arcturus S6, ARTIHIVE, B3 ORGAN, Bytemania, Chipbox, CS-1, CULTBOX, FM-106, fm1-dock, FMEL-1, Frodhes, HERA, Makohai, MORPHEUS, M-Vance, Miku-FM, OberVave family, OPN-1, Quartet, S1Vave, Scintilla, SID-1, SPLITMILK, TastyWaves, VIBE FM Link, Wanderer (27+ firmwares).

## fm1-base (charlesvestal/fm1-base) - MPL-2.0, beta: the other starter base (cloned to vendor/community/fm1-base)
- "A base for FM-1 firmware on felucca-bsp (hugelton/felucca-bsp)": platform layer (screen, drawing and fonts, panel, LEDs, audio, MIDI USB+TRS, storage, a **screen reader**), a **host simulator and a browser (wasm) emulator** running the same app, tools to build/package/install (`tools/build.py`, `fm1_install.py`).
- **MPL-2.0: "an app built on it may use any licence."** Big difference from Dinghy (GPL-3.0 platform from Felucca, so every Dinghy app is GPL-3.0).
- An app is a folder with `app.c`/`app.h` + an **`fm1.toml`** manifest that switches on only the parts it needs: BLE MIDI (`ble`, own stack or JieLi's), BLE central (connect to a keyboard), Bluetooth audio out A2DP (`bt_audio`), USB audio in/out, WiFi (`wifi`), **key velocity and pressure** (`#define APP_TOUCH`, lib/touch.h), second core (`cpu2`), `-O2` DSP units. Template in `template/`, live emulator at charlesvestal.github.io/fm1-base/emu/.
- Status beta; platform interface `include/plat.h` may still change. Proof points: CTL-1 (BLE MIDI), Radio (WiFi); Manifold also builds on it (with two patches).
- Build: `python3 tools/build.py <app-dir> --host` (host sim, Linux/macOS natively), firmware build with the JieLi toolchain (Docker on macOS).

## fm1-dock (joakimeriksson/fm1-dock) - GPL-3.0-only, v0.8.2, on Dinghy: the module host
- Installed once; synths are **modules in its flash**. Hold **HOME** -> picker -> PLAY/SEL loads one. No reflashing. 15 modules: built in CS-1, Scintilla, OberVave + SINE fallback; one-click adds from its page: PROPHET, B3 ORGAN, Niagara Drift, ARTIHIVE, FM-106, FM-1 SID, **AMB-1**, FoMni, MONK-1, FiMba-1, GATOR, **DUB-1**, FMINI-1 (`modules/` has each port).
- Keeps everything the firmware owns: USB updater/installers, rescue (a module that crashes twice is skipped back to the picker/SINE), BLE MIDI on both cores, master EQ in the chip's hardware EQ, MIDI options (channel, CC7 volume, knobs-as-CC, TRS THRU), ABOUT page, crash record and render-load meter in the browser console, SMK-37 support.
- **Module model:** a module is a **table of functions** (`render`, `note`, `ui`, `draw`, ...) at the start of its image (`firmware/dock/hb_module.h`; smallest example `modules/sine/sine.c`, ~150 lines; linker script `modules/module.ld`). Budget: **272 KiB RAM, 16 KiB RAM-code, a settings record, flash banks for presets**; added modules share **296 KiB of flash** on an FM-1. Build `python3 tools/hbmod.py modules/mysynth` -> `build/modules/mysynth.dock`; deploy over USB-MIDI in seconds: `uv run --with python-rtmidi tools/dock.py deploy ...` (also `modules | logs | select | delete | send FILE`), or drop the `.dock` on the web console. Existing firmwares are ported by a `take.py` that wraps the author's code with minimal changes. Catalog entry: `docs/modules/modules.json`.
- For Murmuration: a dock module is the **fastest dev loop** (deploy in seconds, no full flash, crash-safe) and gets us onto every fm1-dock user's unit, but it caps us at 272 KiB RAM / shared flash and GPL-3.0-only, and the dock owns HOME.

## Which base people build on (from the cloned repos' README/BUILDING/LICENSING)
- **Felucca's platform (hugelton/Felucca, GPL-3.0)** is the family tree root: its boot/USB/updater/flash/audio code is carried by SLOOP, Dinghy, fm1-dock, and most from-scratch firmwares (AMB-1 family, x0x, PERF-1, Tuna/Sill, Zen-1, Hortator, Maku, ...) credit it. Felucca's own repo now also points at fm1-base.
- **Dinghy (GPL-3.0)**: 27+ Hub firmwares list it as base (template repo).
- **fm1-base (MPL-2.0, on hugelton/felucca-bsp)**: Manifold, OSR-1/Blop, CTL-1, Radio; AMB-1, X0X, Tessera, Niagara Drift, Mighty Arp, Loom name it too (Charles Vestal's ecosystem).
- **Forks of a whole firmware**: SLOOP (Clipper, ORBIT, winampFM, FM1 Quest, Kitten Synths...), Felucca (Skiff, Mini-Tone, Bunker Evolved, DRIFT...), Hortator (MNM-1, Nauclerus), X0X (TRIBE, X0X-RMX), AMB-1 (HYP-1, Nachtfahrt), PERF-1 (DARK-1), Dinghy's children.
- **The official SDK `m-vave/fm1_open`** is used directly by almost no one. The exception is **CLATTER Pocket**: `firmware/fm1/build.sh --replace` extracts the pinned fm1_open (submodule at `4c7496d`), applies a patch, removes fm1_open's instrument application (screen, projects, presets, samples) and drops its own engine in, keeping the stock V14 layout (VM at 471040); `--stock` builds the unmodified fm1_open with the same toolchain. Others (Nachtfahrt, Aisling, Loom, Karma) cite fm1_open only for hardware facts/licensing. So the real-world path is: Felucca-derived platform (Dinghy / fm1-base / fm1-dock), not the official app.
- Clatter also shows the most thorough host test setup: `make test` (engine unit tests), `make bench` (timing per FM-1 audio block), `make render` (WAVs), `make emu-test` (built package in the FM-1 emulator, i.e. joakimeriksson/fm1-emu), `make emu-strict` (chip alignment rule).
