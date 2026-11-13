# Official FM1 firmware and SDK: research notes (Murmuration project)

Status: COMPLETE (2026-11-13). Nothing was built or run; everything comes from reading the code and docs.
Source studied: `vendor/fm1_open` (FM1 Open V14, the official M-VAVE source and SDK kit), plus `vendor/fm1-emu` docs and `vendor/community/fm1-dock`, `vendor/community/fm1-build`.
All paths are relative to `vendor/fm1_open/` unless they start with `vendor/`.

## Plain-language summary (for Mark)

- **The box:** a 240 MHz two-core JieLi chip, about 512 KB of working memory, 1 MB of flash (about 443 KB of it for program code, 524 KB for saved projects, samples and voices). A 240x240 colour screen, 27 keys, 14 buttons, 7 knobs (endless encoders) plus the volume knob, 41 small LEDs. Stereo 44.1 kHz audio. MIDI in on DIN (TRS jack), USB and Bluetooth, MIDI out on USB and Bluetooth.
- **How M-VAVE's kit is split:** the sound engine **and the step sequencer** are a sealed black box we can't open or change. The screen, buttons, MIDI routing and saving are open C code that we can change. For the browser preview, M-VAVE also ships a readable copy of the engine.
- **Where Murmuration fits:** as a new "brain" in the open part. Every few milliseconds it looks at where the sequencer's playhead is and **rewrites the next steps** (that gives the wander, flock and lock behaviour, with tight timing), and it can also **play extra free notes**, as if someone were pressing keys. It gets its own screen page. The CPU cost is tiny.
- **Building:** the official firmware build only runs on **Windows**. On your Mac the easiest start is the **browser preview**: our code plus M-VAVE's open engine copy, compiled into a web page you can play. All that needs is one free compiler download (WASI SDK). For the real device we'd need Windows: a spare PC, or Windows inside a virtual machine on the Mac (UTM or VMware Fusion are free, Parallels is paid), plus JieLi's free toolchain.
- **Putting it on the FM-1:** through a web page in Chrome over USB, the same way as official updates. M-VAVE's page can always put the original V15 firmware back. The main risk is our own firmware crashing before USB starts. Then the only fix is a hardware trick (a small USB dongle that forces the chip's built-in rescue mode). So we test in the browser and emulator first, and back up your projects and voices before any flash.
- **Licence:** our version has to be open source (GPLv3) and we must publish the exact source for each release. We're allowed to ship M-VAVE's sealed engine with it, but only for FM-1 devices.
- **The alternative, fm1-dock:** a community host firmware with a built-in rescue mode, but it can't run M-VAVE's engine. We'd have to write or borrow our own synth. That's more freedom and much more work.

---

## 1. Hardware

| Item | Finding | Source |
|---|---|---|
| Chip | JieLi AC791N / "WL82" family, PI32v2 CPU core, compiler target `r3` | `app/board/fm1_gpio.h` (header comment), `app/board/fm1_audio.h` ("WL82 ALNK0"), `sdk/manifest.json` |
| CPU clock / cores | 240 MHz, **dual-core** pi32v2 (stock firmware renders the synth on core 1). The kit itself does not state the clock; it reads it at runtime via `fm1_device_clock()`. A free-running 24 MHz timer (TIMER4) is the timing base | `vendor/fm1-emu/docs/recon.md`, `vendor/fm1-emu/PLAN.md` ("240 MHz cycle clock"), `vendor/fm1-emu/docs/stock-firmware.md` (cpu0/cpu1), `sdk/include/fm1_device.h`, `app/board/device.c` |
| Speaker / jack | Built-in speaker plus headphone jack (jack mutes speaker), USB-C, battery | `vendor/fm1-emu/docs/recon.md` |
| RAM | Internal SRAM 0x01C00000 to 0x01C80000 = 512 KiB total (RAM0 about 511 KiB usable). Runtime heap must stay at least 48 KiB (49,152 bytes, build check). Plus 28 KiB of data-cache RAM (7 ways x 4 KiB) | `sdk/config/linker.ld.in`, `sdk/Build.ps1` lines 135-137, 162 |
| Flash (total / code) | 1 MiB SPI NOR, execute-in-place at 0x02000000. App image limit about **443 KiB** (rest: 524 KiB user data, 32 KiB settings, 4 KiB BT, headers) | `sdk/Package.cs` lines 13, 141; `sdk/config/linker.ld.in`; `vendor/fm1-emu/docs/recon.md` |
| User flash (storage) | 536,576 bytes (524 KiB) user partition: 16 project slots in 0..68 KiB, then one shared 456 KiB sample bank, last 5 x 4 KiB sectors = 4 DX7 voice banks + tuning/session prefs. 4 KiB erase sectors | `sdk/Build.ps1` line 346 (`user_bytes=536576`), `app/instrument.h` (GROOVE_SAMPLE_OFFSET etc.), `sdk/include/fm1.h` (flash API) |
| Screen | ST7789 colour LCD, 240 x 240, RGB565 (65k colours), on SPI1 with DMA; DMA band up to 240 x 16 pixels | `sdk/include/fm1.h` (FM1_SCREEN_WIDTH/HEIGHT), `app/board/lcd.inc` ("ST7789 initialization"), `app/board/fm1_lcd_hw.h` |
| Note keys | 27 keys, F3 to G5 (bits 0..26 of `keys`) | `sdk/include/fm1.h` (`struct fm1_controls`) |
| Buttons | 14: OCT_DOWN, OCT_UP, FX, SCL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC | `app/screen.c` line 127 |
| Encoders | 7 rotary encoders (relative detents) | `sdk/include/fm1.h`, `app/board/fm1_input.h` (FM1_NENC=7) |
| Knob | 1 analogue pot = MASTER volume (ADC 0..1023, PB6); battery level also on ADC (PB1) | `app/board/panel.c`, `app/board/device.c` |
| LEDs | 41 single LEDs: one under each of the 14 buttons (0..13) and each of the 27 keys (14..40), multiplexed with the key scan | `sdk/include/fm1.h` (`fm1_led_set`), `app/board/fm1_input.h` |
| Input scan | 11-column key/encoder matrix scanned by a 10 kHz timer interrupt (TIMER5) | `app/board/device.c`, `app/board/fm1_input.h` |
| Audio | Stereo, 44.1 kHz nominal (hardware actually 44,118 Hz), 24-bit I2S (ALNK0) to the output DAC, 11.2896 MHz MCLK. Blocks of 128 frames (about 2.9 ms). Samples are signed Q23. No analogue input | `sdk/include/fm1_block.h`, `app/board/fm1_audio.h` |
| Other audio | USB audio in (playback from computer, mixed in) and out (recording); Bluetooth A2DP music in | `sdk/include/fm1_audio_io.h`, `app/audio_output.c` |
| MIDI | Inputs: DIN (via TRS jack), USB, BLE. Outputs: USB and BLE (README); API has a DIN port id too, real ports given by `fm1_midi_output_ports()` bitmask. BLE can be peripheral or central | `README.md` (MIDI section), `sdk/include/fm1.h` |
| Storage | Internal flash only (no SD card). Raw sector API, not transactional | `sdk/include/fm1.h` |

## 2. Architecture of the official app

### 2.1 Who owns what

| Part | Open or sealed | Where |
|---|---|---|
| Startup (`_start`), RTOS (FreeRTOS-style tasks), USB, Bluetooth, flash driver, firmware-update receiver | Sealed binary | `sdk/lib/libfm1_engine.a` (one 1.45 MB ELF object, `engine_startup.S.o`, symbols partly obfuscated as `fm1_r_<hash>`) |
| **Sequencer, arpeggiator, voice allocation, DX7/303/808/PSG/pluck/sampler synths, effects, project apply/capture, undo** (all `groove_*` functions in `app/instrument.h`) | **Sealed binary** on the device | same archive (exports `groove_sequence_*`, `groove_arp_*`, `groove_fm_*`, `groove_edit_*` ...) |
| Same sequencer + sound engine as **readable C**, used only for the browser simulator | Open (GPL + exception) | `web/engine/sequencer.c`, `web/engine/sound.c`, `web/engine/edit.c`, `web/engine/effects.c`, `web/synth/*` (msfa/Dexed-style DX7 core) |
| Panel UI, screen drawing, key/encoder handling | Open | `app/screen.c` (154 KB, the whole UI) |
| MIDI routing (in/out/thru/clock out) | Open | `app/midi_router.c` |
| Project / preset / sample / transfer storage | Open | `app/project.c`, `app/presets.c`, `app/samples.c`, `app/transfer.c`, `app/fm_library.c` |
| Board drivers: audio I2S, LCD, key matrix, timers | Open | `app/board/*` |
| Final output mix (master gain, USB/BT audio mixing) | Open | `app/audio_output.c` |

The engine calls these app functions (read from the archive's undefined symbols): `groove_screen_init`, `groove_screen_control`, `groove_midi_init/poll/note/clock/transport/panic/mode/track_reset/clock_reset`, `groove_project_init/poll/name/metadata/scratch`, `groove_samples_init/poll`, `groove_transfer_init/poll`, `groove_fm_library_init`, `groove_fm_program`, `fm1_audio_start/suspend/resume`, plus `fm1_app_midi_received` and `fm1_app_sysex` (weak defaults in the engine, overridden by the app).

### 2.2 Main loop (control task)

There is no `main()` in the app. The engine's control task repeatedly runs a poll sequence. The open web copy shows the order (`web/engine/sound.c` `fm1_web_control`, about line 1043):

`groove_midi_poll()` -> `groove_samples_poll()` -> `groove_project_poll()` -> `groove_transfer_poll()` -> `groove_edit_poll()` -> **`groove_screen_control()`** -> `effects_poll()`

In the simulator this runs every 10 ms (`web/engine/Simulator.c` `sim_render`); on the device it is woken by the timer and by `fm1_control_request()`. `groove_screen_control()` (`app/screen.c` line ~2564) is effectively the app's main loop body: read controls, update MASTER, health warnings, handle buttons/keys/encoders (`apply_controls`), redraw at most every 33 ms (~30 fps) in 16-row DMA bands (`paint_flush`).

### 2.3 Audio callback

- `fm1_audio_irq()` in `app/board/audio.c` fires once per 128-frame block (~2.9 ms) from the I2S DMA. It calls `fm1_engine_render()` (sealed engine: sequencer tick + all voices + FX) then `fm1_output_mix()` (`app/audio_output.c`: master gain, USB/Bluetooth audio in, USB recording out), then copies into the DMA half-buffer.
- **The sequencer runs inside the audio interrupt**, once per block: `groove_sequence_render()` (`web/engine/sequencer.c` line 377) advances a phase accumulator by `tempo*4*128` per block; a 16th-note step fires when it passes `44100*60`. So steps are 16ths, timing resolution is one block (2.9 ms).
- Anything called from audio must be in RAM (`FM1_AUDIO_CODE` / `FM1_DSP_CODE` sections, `sdk/include/fm1.h`), because flash is unreadable during flash writes. Build.ps1 checks this.

### 2.4 How a note reaches the FM engine

Three routes:
1. **Panel key** (`app/screen.c`): key press -> `post(0x90|ch, note, vel)` (line 321) -> `groove_midi_local()` (`app/midi_router.c`) -> finds tracks whose input channel matches -> `fm1_midi_post()` (SDK, queues a short MIDI message into the instrument's input). The engine then calls its internal `groove_note()` (`web/engine/sound.c` line 420) which allocates a voice.
2. **External MIDI** (DIN/USB/BLE): engine routing task -> `fm1_app_midi_received()` (`app/midi_router.c`) -> `fm1_midi_post()`.
3. **Sequencer**: inside the engine, `sequence_event()` (`web/engine/sequencer.c` line 167) reads `pattern[track][step]` and calls `groove_note(track, note, vel, 1)`. It reports to the app via `groove_midi_note()` for MIDI out.

Default channel map: tracks 1-7 = MIDI channels 1-7, track 8 = channel 10 (`groove_channel()` in `app/instrument.h`).

### 2.5 SDK API surface (key functions)

Public SDK headers: `sdk/include/fm1.h`, `fm1_device.h`, `fm1_engine_control.h`, `fm1_audio_io.h`, `fm1_block.h`, `fm1_sea.h`. Instrument API (sealed but declared): `app/instrument.h`, `app/fm_patch.h`.

| Area | Functions | Header |
|---|---|---|
| Play notes (live) | `fm1_midi_post(msg, len)` (control task only; note on/off, CC, program change into the instrument) | `fm1.h` |
| Sequencer pattern | `groove_sequence_edit(track, step, note, vel)`, `groove_sequence_replace/read(track, first, cells, count)`, `groove_sequence_chord`, `groove_sequence_length/_set` (16/32/48/64), `groove_step_setting/_edit` (gate, probability, tie, chord), `groove_sequence_view`, `groove_get_view` (playing, play_step, tempo...) | `instrument.h` |
| Transport / tempo / clock | `groove_tempo_edit`, `groove_tempo_tap`, `groove_tempo_current`, `groove_clock_set` (internal/MIDI); start/stop by posting 0xFA/0xFC via `fm1_midi_post`; `fm1_engine_stop` | `instrument.h`, `fm1_engine_control.h` |
| Arp | `groove_arp_set/enabled/setting/edit` | `instrument.h` |
| Tracks / voices | `groove_source_set(track, GROOVE_DX7/303/808/PSG/PLUCK/SAMPLE)`, `groove_track_role_set` (NORMAL/PLAY/OFF), `groove_mono_set`, `groove_mix_toggle` (mute/solo), `groove_control_edit` (program/volume/cutoff) | `instrument.h` |
| DX7 patches | `groove_fm_copy/edit/import(track, patch[156])`, `groove_fm_program`, `groove_fm_factory`, `groove_fm_unpack/pack`, `groove_fm_library_read/write` (4 banks x 32), `groove_adsr_edit`, `groove_operator_toggle`, `groove_lfo_edit` | `instrument.h`, `fm_patch.h` |
| Tuning (microtonal / scales) | `groove_tuning_set/get(track, main[12], alt[12])` cents per pitch class | `instrument.h` |
| Parameter locks | `struct groove_sequence_options.lock[16]`, `groove_sequence_options_set` | `instrument.h` |
| Screen | `fm1_screen_init`, `fm1_screen_fill(x,y,w,h,rgb565)`, `fm1_screen_blit` (blocking), `fm1_screen_submit/pending` (DMA, max 240x16 px) | `fm1.h` |
| Input | `fm1_controls_read(&state)` -> 27 key bits, 14 button bits, 7 encoder deltas, knob ADC, battery ADC. Polled, no event queue | `fm1.h` |
| LEDs | `fm1_led_set(index 0..40, on)` (on/off only) | `fm1.h` |
| MIDI out | `fm1_midi_send`, `fm1_midi_send_port(port, msg, len)`, `fm1_midi_ready_ports`; incoming hooks `fm1_app_midi_received`, `fm1_app_sysex` | `fm1.h` |
| Bluetooth | `fm1_bluetooth_configure`, `fm1_ble_set_role/scan/connect/...` | `fm1.h` |
| Flash storage | `fm1_flash_size/read/write/erase` (4 KiB sectors, raw, not transactional), `fm1_flash_map` (read-only mapping); higher level `groove_project_save_slot/load_slot`, `groove_crc32` | `fm1.h`, `fm1_device.h`, `instrument.h` |
| Timing | `fm1_millis()` (ms, wraps), `fm1_device_ticks()` (24 MHz), `fm1_device_delay(ms)`, `fm1_control_request()` | `fm1.h`, `fm1_device.h` |
| Audio / engine | `fm1_engine_render`, `fm1_engine_pause/resume` (edit transaction), `fm1_engine_output_level`, `fm1_engine_stats_read`, `groove_audio_stats` (render ticks, peak, deadline, overloads) | `fm1_engine_control.h`, `instrument.h` |
| RNG | **None in the SDK.** The sequencer uses a private xorshift32 (`web/engine/sequencer.c` line 188) for step probability. We write our own (xorshift/PCG) seeded from `fm1_device_ticks()` | - |

### 2.6 Tracks / sequencer data structures (`app/instrument.h`)

- 8 tracks (`GROOVE_TRACKS`), up to 64 steps each (`GROOVE_STEPS`), per-track length 16/32/48/64.
- `struct groove_step { uint8_t note, velocity; uint16_t drums; }`. For melodic tracks `drums` packs: bits 0-4 chord id, 5-8 gate (0 = 50%, 15 = full step), 9-11 probability (0 = always, 1-7 = n/8), bit 12 tie, bit 13 alt tuning. Velocity 0 = empty step.
- `struct groove_sequence_options`: swing, metronome, count-in, 16 user chord tables, 16 parameter locks.
- `struct groove_project` (exactly 4,064 bytes, fits one 4 KiB sector): `step[8][64]`, `preset[8]` (223-byte timbre each, DX7 156-byte expanded patch), tempo, mute/solo, name[12], effects, sequence options, arp[8][2]. 16 project slots plus 16 read-only factory projects.
- Track roles: NORMAL (plays the pattern), PLAY (live only, keeps timbre across project changes), OFF.
- Voice capacity per track type: DX7 8, 303 4, 808 11, PSG 8, pluck 8, sampler 24 (`web/engine/sound.c` line 302); the engine sheds voices under CPU load ("CPU GUARD - VOICES ADAPTED").

## 3. Where a generative engine plugs in

**Constraint:** on the device the sequencer is sealed, so we **cannot add a new sequencer mode or track role inside the engine**. (We could in the browser copy `web/engine/sequencer.c`, but then the device would behave differently, so don't.) Everything we add lives in the open app and talks to the engine through the declared API.

### 3.1 Hook options (best first)

1. **Pattern rewriting ("Turing Machine on the real sequencer")** — recommended core.
   A Murmur module, polled from the control loop (add `murmur_poll()` at the top of `groove_screen_control()` in `app/screen.c`, or right before it), reads the playhead with `groove_get_view(track, 0, &v)` (`v.playing`, `v.play_step`, `v.tempo`, `v.sequence_length`) and rewrites the step(s) just **ahead** of the playhead with `groove_sequence_replace(track, first, cells, count)` or `groove_sequence_edit(...)`.
   - Timing stays sample-accurate (the sealed sequencer plays the notes in the audio interrupt).
   - We get gate length, ties, chords, per-step probability (0..7/8), alt tuning and parameter locks for free from `struct groove_step` bits.
   - "Lock" = stop mutating, so the loop repeats (the motif). "Drift" = mutate one step per pass with probability set by a knob. "Flock" = pull pitches toward the motif; "slip free" = loosen. This maps directly onto Turing Machine / Marbles ideas.
   - Caveats to test: edits may mark the project dirty and add undo checkpoints (`groove_edit_checkpoint`, `groove_project_touch` are visible in `web/engine/sound.c`); edits that change something briefly take the audio gate. Rewrite at most a few steps per poll.
2. **Live notes ("birds" off the grid)**. Generate note on/off ourselves and send them with `fm1_midi_post()` (control task only) to a track's input channel, ideally a track in **PLAY** role (`groove_track_role_set(t, GROOVE_TRACK_PLAY)`), which is meant for live playing and doesn't record. Good for free-floating Tombola-style bounces at any rate. Timing resolution = how often the control loop runs (about every 10 ms in the simulator; to be measured on hardware with `fm1_millis()`), so expect a few ms of jitter. The arpeggiator (`groove_arp_*`) can also be fed this way.
3. **Our own UI page**. `app/screen.c` has a page enum (line 126: `OVERVIEW, STEPS, FM_EDIT, ... ARP_EDIT, STARTUP`). Add a `MURMUR` page, entered with an unused button combo, drawn with the existing `text()`/`paint_fill()` helpers into the 240x240 screen, the 7 encoders as Murmur controls, the 27 key LEDs as a "flock" display.
4. **Scale awareness (Marbles)**: use per-track tuning `groove_tuning_set()` for non-12-TET scales, and quantise generated notes to a scale table in our code.
5. **Persistence**: Murmur settings can't go into `struct groove_project` (fixed 4,064-byte layout checked by the sealed engine). Options: a spare 4 KiB sector in the user partition via `fm1_flash_*` (must not collide with the layout in `app/instrument.h`: projects 0..68 KiB, samples, then 5 library/tuning sectors; the sample bank end has slack only if samples are smaller), or pack into the 12-character project name / sequence options. Needs care.
6. **Not recommended: the audio interrupt.** Code there must be in RAM (`FM1_AUDIO_CODE`) and shares a 2.9 ms deadline with every voice.

### 3.2 CPU budget

- Audio block: 128 frames at 44.1 kHz = **2.90 ms**. `deadline_ticks = 24,000,000 * 128 / 44,100 = 69,659` ticks of the 24 MHz timer (`web/engine/sound.c` line ~330). At the 240 MHz core clock that is about **697,000 CPU cycles per block per core**, and the engine fills most of it with voices (it sheds voices under load: "CPU GUARD - VOICES ADAPTED", `app/screen.c`).
- Generative logic belongs in the **control task**, not audio. A Murmur step decision (a few dozen comparisons, an xorshift, a scale lookup) costs maybe 1,000-5,000 cycles: negligible next to the screen redraw the control task already does (up to 240x240 RGB565 in 16-row bands at ~30 fps).
- Rule of thumb: keep `murmur_poll()` under ~50,000 cycles (about 0.2 ms) per call and never block, wait, or touch flash in it.
- Live stats to watch: `groove_audio_stats()` (render ticks, peak, overloads), `fm1_audio_stats_read()` (DMA overruns), `fm1_engine_stats_read()` (underruns, MIDI dropped).
- Memory: no stated free-RAM figure; the build fails if the heap drops below 48 KiB. Keep Murmur state small and static (a few KB is fine).
- Code size: app image must fit about **443 KiB** (`sdk/Package.cs` line 141: 0xFF000 flash limit minus 524 KiB user area, 4 KiB BT, 32 KiB settings (VM), 16 KiB header, etc.). How much of that the stock Open build already uses is unknown until it is built (Build.ps1 prints "app image bytes").

## 4. Build paths

### (a) Official Windows toolchain
- Needs Windows x64, PowerShell, `curl.exe`, `tar.exe`, and **JieLi Windows toolchain 2.5.3** (PI32v2 clang 4.0.1) from `https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe`; set `FM1_PI32_TOOLCHAIN=C:\JL\pi32` (`README.md`, Build section).
- `sdk/Build.ps1` checks SHA-256 of 22 toolchain files (`.exe`/`.dll`, `sdk/manifest.json` `external_toolchain`) and every SDK file, then compiles `app/**/*.c` with `clang -target pi32v2 -mcpu=r3 -flto -O2 ...` (line 358), links with `pi32v2-ld.exe` + `LLVMgold.dll` against `libfm1_engine.a`, checks the ELF (audio code in SRAM, heap >= 48 KiB, required symbols), and packs `.fwsc` with `sdk/Package.cs` (C#, compiled on the fly by PowerShell `Add-Type`).
- Local test build: `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'` -> `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc`. Distribution build also needs `FM1_SOURCE_URL` (GPL source link baked into the web page).
- Assessment: the only path M-VAVE supports, and the only one that links the sealed engine with the exact compiler it was built for. Mark has a Mac, so this means a Windows machine or VM.

### (b) Building on a Mac
- **JieLi also publishes a Linux toolchain** (`jieli-linux-toolchains-20250324.1`, `https://pkgman.jieliapp.com/s/linux-toolchain`). Same clang 4.0.1 family with `pi32v2`. It runs on a Mac inside **Docker** (`--platform linux/amd64`); fm1-emu verified this, and FM-1 SID "builds on macOS with the JieLi toolchain in Docker, the image byte-identical to the one built on Linux" (`vendor/fm1-emu/docs/recon.md`, `vendor/fm1-emu/PLAN.md` line ~398).
- The whole community (Felucca, fm1-dock, 150+ firmwares) builds this way: `build.sh` + JieLi Linux toolchain + the public JieLi AC79 SDK (`vendor/community/fm1-dock/build.sh`, `vendor/community/fm1-build/README.md`).
- **But FM1 Open will not build unchanged with it**: `Build.ps1` insists on the Windows 2.5.3 file hashes (`clang.exe`, `LLVMgold.dll` ...). To use the Linux toolchain we'd need our own build script that repeats Build.ps1's compile/link/check/pack steps (Package.cs logic ported to Python). Risk: the Linux toolchain version (2025-03-24) may differ from Windows 2.5.3; the engine archive has no LLVM bitcode, so only our app's LTO step depends on the compiler version, which makes a mismatch less likely to bite, but it is untested and M-VAVE explicitly says update kit and toolchain together. Not aware of anyone building FM1 Open this way (to verify).
- **Windows on a Mac**: Apple Silicon Macs can run Windows 11 ARM in Parallels/UTM/VMware Fusion; x64 `.exe` toolchains run there under Windows' built-in x64 emulation. Likely works (PowerShell, curl, tar ship with Windows 11) but untested. Wine/CrossOver: possible in principle but PowerShell + C# `Add-Type` + the JieLi installer make it fragile; not recommended.
- **No known stock-LLVM build**: upstream LLVM has no pi32v2 backend, so a stock clang cannot produce FM-1 code.

### (c) WASI web preview (browser simulator)
- `tools/Build-Web.ps1 -LocalPreview` compiles `app/*.c` (excluding `app/board/`), `web/engine/*.c`, `web/synth/*.c`, `third_party/synth/*.c` with **WASI SDK 27 clang** and flags `-DFM1_HOST_TEST -DFM1_OPEN_WEB -O2 -mexec-model=reactor` into `simulator.wasm`, then embeds it in `build/preview/index.html` (`tools/Build-Web.ps1` lines ~95-105).
- Here the sequencer and synths are the **open C copies** (`web/engine/sequencer.c`, `sound.c`), not the sealed engine. Our app-level Murmur code (screen.c page + poll calling `groove_*` API) compiles unchanged into it.
- **This works on a Mac**: WASI SDK 27 has macOS builds (arm64 and x86_64) on GitHub. The PowerShell script is Windows-flavoured (`clang.exe`, `curl.exe`, `tar.exe`, `\\?\` paths), but the actual compile is one clang command, easy to redo in a small shell script. Alternatively, because everything compiles with `FM1_HOST_TEST`, the same sources could even be built as a native Mac program with Apple's clang for quick tests.
- Assessment: **best place to develop and hear Murmur** without risking the device. It is an approximation: the device runs the sealed engine; M-VAVE says the browser simulator previews the instrument.

### (d) fm1-dock modules
- fm1-dock (`vendor/community/fm1-dock`, GPL-3.0-only) is a host firmware installed once; synths are **modules in its flash**, picked by holding HOME. It keeps USB MIDI, the updater, the crash log and a **USB rescue** (hold OCT- at power-on; two boot crashes in a row also enter it) (`README.md`, `docs/RULES.md`).
- A module supplies `app_audio(int32_t *out, uint32_t n)` (audio interrupt, 256 frames = 5.8 ms, Q15) and `app_main()` (its own loop, must call `platform_poll()` often) (`docs/API.md`). Each module gets about **272 KiB RAM**; add-on modules share **296 KiB of flash** on an FM-1. Deploy over USB in seconds with `tools/dock.py deploy`; "Try it" runs it in fm1-emu in the browser.
- **The official M-VAVE engine cannot be a dock module**: it is a whole firmware with its own startup, RTOS, USB and Bluetooth stacks and a 1.45 MB sealed library. So the dock route means **writing our own sound engine** (or reusing open DSP: the open DX7 core in `vendor/fm1_open/web/synth/` (msfa/Dexed lineage), Melodee's FM6 engine, or AMB-1's generative engine already ported as a module).
- Builds with the JieLi **Linux** toolchain + AC79 SDK, on a Mac via Docker (`build.sh`), or in the cloud with the Firmware Hub's shared GitHub Actions workflow `zvenson/fm1-build` (no local toolchain at all; produces attested `.fwsc` releases).

### Recommendation

Two-track plan:

1. **Develop Murmur first in the WASI web preview (path c) on the Mac.** Write Murmur as app-level C on top of the official `groove_*` API (pattern rewriting + live `fm1_midi_post` notes + a MURMUR screen page), and hear it in the browser. Mark installs: **WASI SDK 27 for macOS** (free download from github.com/WebAssembly/wasi-sdk, ~100-500 MB) and nothing else (macOS already has Python 3, a browser and a shell); an agent writes a small `build-web.sh` replacing the PowerShell script. No device risk.
2. **For the real device, build the official firmware on Windows (path a)**, either a borrowed Windows PC or **Windows 11 ARM in a VM** on the Mac (Parallels Desktop, VMware Fusion (free) or UTM (free)), plus **JieLi toolchain 2.5.3** from the README link. This is the only build that links the sealed engine the way M-VAVE tested. Optional later experiment: a Mac/Docker build with the JieLi Linux toolchain and a ported Build.ps1, only if its output can be checked against the Windows build.

Choose path (d) instead only if we decide to write our own synth engine (more freedom, much more work, no DX7 library/sequencer/projects for free). Given Murmur is a note engine, riding on the official engine is the shortest route.

## 5. Flashing and recovery

### How firmware gets on the device
- **USB MIDI SysEx from a browser** (Chrome/Edge, Web MIDI). The kit builds an updater page with the firmware embedded (`sdk/Update.html.in` + `sdk/WebUpdate.js`; output `build/official-web/FM1-Official-Open-Source.html`). M-VAVE's hosted version is the workbench at `https://open.m-vave.com/fm1-workbench` (`README.md`).
- Protocol (`sdk/WebUpdate.js` header and lines ~405-450): device identity query, capability query (family, build hash), arm with size + build tag, then SysEx `F0 22 24 35 7F F7` reboots into the bundled vendor OTA loader (`sdk/tools/pack/ota.bin`), the page serves the image, the device reboots and the page re-reads the build hash to confirm.
- Integrity is CRC-16 only, no cryptographic signature (`vendor/fm1-emu/docs/recon.md`). Version checks live in the updater page, not the device.
- Community alternatives: the FM-1 Firmware Hub updater (`fm1.designburgapps.com` / thefirmwarehub.com), fm1-dock's page or `tools/fm1_install.py` (Python + mido).

### Getting back to stock
- The kit ships M-VAVE's original **V15 firmware** (`sdk/firmware/FM-1_015.fwsc`, SHA-256 checked in Build.ps1 line 438) and the distribution updater page embeds it as a "return to original V15" option, which also restores the factory voices (`WebUpdate.js` `restoreFactory`). README: "The workbench supports returning to original V15 and migrating from compatible third-party firmware."
- **Back up first**: projects, the 4 DX7 voice banks (groups A-D exported separately) and the sample bank. Firmware switches don't keep formats compatible.

### Bricking risk
- **Normal case is low risk**: the updater and loader never rewrite the bootloader (`uboot.boot`, boot config are copied byte-identical from the SDK, `sdk/Package.cs`), so a failed app write normally leaves the loader reachable for another try.
- **Our firmware crashing is the main practical risk.** The Open app has no documented "hold a key at power-on" rescue (fm1-dock has one: hold OCT-). If our app crashes before USB comes up, the browser updater can't reach it. The SDK has `fm1_device_recovery()` (`sdk/include/fm1_device.h`), undocumented and unused by the app; worth asking M-VAVE or testing in the emulator.
- **Last resort**: the chip's mask-ROM USB download mode (enumerates as `WL80UBOOT`, USB 4C4A:8057), reachable with a small RP2040 "USB key" dongle on the USB data lines at power-on, plus `jl-uboot-tool` / FM-1-Transporter to rewrite the whole 1 MiB flash (`vendor/fm1-emu/docs/recon.md`). The FM-1 has **no recovery button and no test pads**. Reported to have worked for a user, but it is a hardware-hacker procedure.
- **Never send `F0 22 24 35 7D F7` by hand** (drops into mask-ROM mode) (`vendor/fm1-emu/docs/recon.md`).
- Power: keep the device charged/powered during writes; M-VAVE: "A successful transfer does not guarantee data preservation or recovery from interrupted power" (`sdk/WebUpdate.js` line 4).
- Mitigation: test every build first in the WASI preview and in fm1-emu (the emulator runs stock V15 and community `.fwsc` files, so it can probably run an FM1 Open build too) before flashing; keep the stock V15 updater page saved offline.

## 6. License implications for publishing our fork

| Piece | License | What it means for Murmuration |
|---|---|---|
| App sources (`app/`, `web/`, `tools/`, `sdk/*.ps1/.js/.cs`, headers) | **GPL-3.0-only with the FM1 SDK linking exception** (`LICENSE.md` lines 5-19) | Our fork and every file we add that is combined with it must be GPLv3. When we publish a firmware we must publish the matching **complete source plus build/install scripts** (this is why `Build.ps1 -Package` demands `FM1_SOURCE_URL`, an HTTPS link to the matching source archive; a moving `tree/main` link doesn't count, `README.md`). |
| Linking exception | GPLv3 section 7 additional permission (`LICENSE.md` line 11) | Lets us legally ship our GPL app linked with the closed `libfm1_engine.a`. We don't have to (and can't) publish the engine's source. Keep the exception text on files we derive from theirs. |
| Sealed engine `sdk/lib/libfm1_engine.a` | M-VAVE proprietary permission (`THIRD_PARTY.md` "M-VAVE engine permission") | Free to copy, link, and **redistribute in binary form, commercial or not, but only for M-VAVE FM1 devices**. Must keep notices and include `THIRD_PARTY.md`. No warranty. |
| Boot/update files, stock V15 recovery image, factory DX7 bank | Apache-2.0 (`THIRD_PARTY.md` "Boot/update resources") | Can redistribute; keep the Apache license and notices. |
| DSP origins (Open303, DaisySP/Plaits, stmlib, emu2149, SEA: MIT; MSFA/Dexed: Apache-2.0; FreeRTOS, micro-ecc, newlib, compiler-rt) | as listed in `THIRD_PARTY.md` | Keep `THIRD_PARTY.md` in the release. |

Practical checklist for a public release:
1. Public GitHub repo of the whole fork (app + SDK files unchanged + our build script), GPLv3 `LICENSE.md` and `THIRD_PARTY.md` kept intact.
2. Tag a release; point `FM1_SOURCE_URL` at that tag's source archive (e.g. `https://github.com/<user>/murmuration/archive/refs/tags/v0.1.zip`).
3. Mark our changes (file headers / changelog), keep M-VAVE copyright lines.
4. Don't claim M-VAVE endorsement; use a different update product name/version if we diverge (`app/version.h` `FM1_UPDATE_PRODUCT` must match `FM-1_8xxxxxx`, Build.ps1 line 292).
5. Ideas borrowed from Mutable Instruments (Marbles), Music Thing (Turing Machine) etc. are fine as ideas; if we copy actual code, check its license (Mutable's code is MIT, GPL-compatible).

If we went the fm1-dock route instead, everything would be plain GPL-3.0-only (fm1-dock's `LICENSING.md`) with no proprietary part.

## 7. Open questions and risks to check

1. Does the Open app have any power-on rescue key? Only `fm1_device_recovery()` exists, undocumented. Ask on forum.m-vave.com or test in fm1-emu.
2. Can fm1-emu run an FM1 Open `.fwsc`? Its catalog lists stock V13/V15 and community firmware; not confirmed for Open V14.
3. Do sequencer rewrites during playback create undo checkpoints or mark the project dirty every time? Test in the web preview.
4. How often does the control loop run on hardware? Measure with `fm1_millis()`.
5. How much of the ~443 KiB code limit and 512 KiB RAM does the stock Open build already use? Only known after one Windows build (Build.ps1 prints it).
6. Is the JieLi Linux toolchain (Docker on Mac) output identical to Windows 2.5.3 for this SDK? Untested; nobody is known to build FM1 Open that way.
7. Newer FM-1 units (since autumn 2026) have a different flash chip (0xB36014, per fm1-dock 0.8.1 notes); the Open SDK's handling of it is unknown.

Blocked domains: none hit. No web fetches were needed; everything came from the already-cloned repos.
