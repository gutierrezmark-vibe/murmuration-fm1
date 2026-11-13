# Emulator builder: working notes (progress log)

Saved after every step so work survives a session ending.

## Findings so far (2026-11-13)
- vendor/fm1-emu is at commit 3e3fb27 (2026-11-11 00:54 +0100, "Merge pull request #158 package-url"),
  workspace version 0.4.0.
- The web page is a flat set of static files (web/build.sh copies them):
  index.html style.css main.js persistence.js tryout.js worklet.js jit.js fwsc.js firmwares.json
  fm1-emu-report.pdf og.png + fm1_web.wasm (built from crates/fm1-web, Rust, wasm32-unknown-unknown).
  smk37/ subpage: index.html firmwares.json og.png + copies of the JS + wasm.
- Live site https://joakimeriksson.github.io/fm1-emu/: every JS/HTML/CSS/JSON file is byte-identical
  to the repo's web/ copies. Live fm1_web.wasm (3,390,407 bytes, etag 6af3af39-33bbc7, last-modified
  2026-11-10 23:56:41 GMT) was published 2 minutes after the repo's last commit, so it matches.
- No SharedArrayBuffer: main.js posts a copy of the wasm bytes to the AudioWorklet; the worklet
  compiles its own instance. GitHub Pages sends no COOP/COEP headers, so none are needed.
  Needs: correct MIME `application/wasm` (fetch().arrayBuffer() is used, so even that is not strict),
  `text/javascript` for modules, and a secure context for AudioWorklet (http://127.0.0.1 / localhost count).
- Firmware packages: firmwares.json entries -> fetched at run time from authors' sites / thefirmwarehub.com
  (fwsc.js fetchPackage). Local file: "Open .fwsc..." button or drag-drop onto the synth (openLocal).
- URL params: ?fw=<id> &mhz=<clock> &embed=1 (device only) &package=https-URL&name= ;
  try-out: &flash=PATH (sector records: u32 LE offset + 4096 bytes) &script=PATH (FM1_BENCH_KEYS
  syntax: `ms:mHEX` MIDI, `ms:id`/`ms:id^` key down/up, `ms:eN:clicks` encoder, `ms:pot:N`), same origin only.
  &jit=0, &ahead=, &latency=playback.
- Worklet exports used: fm1_boot_fwsc, fm1_render, fm1_out_l/r, fm1_lcd, fm1_lcd_revision, fm1_leds,
  fm1_key, fm1_enc, fm1_pot, fm1_midi, fm1_bench_script, fm1_ms, fm1_halted, fm1_flash*, fm1_alloc, fm1_jit,
  fm1_ahead; the JIT import env.fm1_jit_compile.
- When embedded on the same origin, the page postMessages {source:"fm1-emu", type:"tryout", state} to parent.
- Native alternative: fm1-live prebuilt for macOS arm64 on GitHub releases (README "On your computer").

## Progress
- [x] site assets in emulator/site/ (JS/HTML/CSS/JSON copied from vendor/fm1-emu/web = live; fm1_web.wasm
      downloaded from the live site, sha256 4fe2aa05511c32d6e230afa8f4027323df41e358d1922ae8a44f47e2b0d5fd14;
      smk37/ wasm identical)
- [x] serve.py (stdlib, /usr/bin/python3 3.9): 127.0.0.1 only, port 8642 (+19 fallbacks), no-store caching,
      /my-firmware/ folder; each my-firmware/*.fwsc appears at the top of firmwares.json as id
      my-<name>-<sha8> (page pins package bytes by id in IndexedDB, so the hash keeps rebuilds fresh);
      /?fw=my-<name> redirects to the newest build; /my-firmware/list.json lists them.
- [x] Start Emulator.command (zsh, executable): reuses a running server, else runs serve.py and opens Safari at
      ?fw=my-murmur if my-firmware/murmur.fwsc exists, else ?fw=felucca&mhz=100.
- NOTE: in the agent's environment listening sockets are blocked (PermissionError even unsandboxed), and
  a hook forbids proxy-skipping flags on curl. So the agent can't test HTTP serving live; it tests the
  handler over a socketpair instead. Mark's own Terminal (double-click) is not under that sandbox.
- [x] Packages: thefirmwarehub.com/fw/<id>-<ver>.fwsc, CORS `*`. firmwares.json URLs go stale (aisling-0.5.1,
      x0x-1.2.0 404); the page then falls back to the Hub's catalog.json (felucca 1.8.2, x0x 1.2.2, aisling 1.4).
      Copies in emulator/test-packages/.
- [x] Headless: `node vendor/fm1-emu/web/smoke.mjs emulator/site emulator/test-packages/felucca-1.8.2.fwsc`
      -> 3 s = 132352 audio frames, 57600 lit px, not halted; MIDI note level 0.0000 -> 0.0351. PASS (0.9 s).
- [x] headless verification: smoke test PASS (felucca); tools/listen.mjs still to write
- [x] README.md and DEV-LOOP.md first drafts written (DEV-LOOP route (b) still to check against vendor/fm1_open)
- [x] tools/listen.mjs written (WAV + PNG screenshots + report.json, pass/fail). Results @100 MHz:
      felucca 1.8.2 + MIDI/key script: PASS, 5.1x real time, sound 6/6 s, 42 distinct screens.
      aisling 1.4 (generative, no input): PASS, 6x, sound from s3 (rms ~0.07), 33 distinct screens.
      x0x 1.2.2 + PLAY press: screen OK (20 distinct) but silent 0/8 s -> investigating (needs a pattern?).
      -> x0x resolved: pattern was empty. Script "1200:F3,1300:F3^,...,2200:PLAY,2300:PLAY^" -> PASS, sound 7/8 s.
- [ ] serve.py handler test over socketpair: killed twice (exit 137); untestable here. Live test = Mark's double-click.
- README.md and DEV-LOOP.md exist (written 06:56). Coordinator note: Mac dev route = fm1_open WASI preview
  (WASI SDK 27 macOS); real .fwsc = Windows + JieLi 2.5.3, or JieLi Linux toolchain in Docker (research/_parts/build-methods.md).
- [x] Official kit firmware vendor/fm1_open/sdk/firmware/FM-1_015.fwsc boots in fm1-emu headless: PASS @100 MHz,
      3.7x real time, MIDI ch2 note + C4 key -> sound 5/8 s, 40 distinct screens. (/tmp/listen-stock15)
- fm1_open = whole M-VAVE V14 app (C sources + binary engine SDK), built with JieLi Windows 2.5.3 -> no V14 .fwsc
  published on reachable sites (not on the Hub). So "fm1-emu runs an fm1_open build" is likely (it runs V15 = the kit's
  base, both cores) but unproven until we build one. Community route: JieLi Linux toolchain (pkgman.jieliapp.com,
  NOT allowed yet) in Docker Desktop linux/amd64; 156 community firmwares built that way run in fm1-emu.
