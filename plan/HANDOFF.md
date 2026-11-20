# Handoff prompt: paste this into a new chat

> **20 Nov 2026, 12:35: v3 ORRERY MVP READY FOR MARK (newest; read this first).** All four helpers finished and merged
> into `v3-orrery` (tag `v3-orrery-mvp`). CI green on dev-v3-fw (run 44791789575, 27 tests). Emulator 240 MHz: PASS;
> CPU peak 60% (PULSAR), others 51-56%; screen ~20 fps; RAM nearly full (~1.8 KB left). Installed in
> emulator/my-firmware/murmur.fwsc (v2 backed up in backups/). Demo: firmware/docs/audio/v3-demo.wav = Desktop
> "Murmuration 3 ORRERY demo.wav" (160 s: NEBULA held chord -> PULSAR REC flare -> AURORA tune -> canon). Screens:
> firmware/docs/img/v3-*.png. Notes: firmware/NOTES.md v3 section. Known limits: worlds 5-8 less polished, comet
> melodies are short phrases, not checked on real hardware. Waiting for Mark's verdict. main untouched, nothing flashed.

> **WHY SESSIONS "DROP" (diagnosed 20 Nov):** Brio (2.1.1) stops a session exactly **10 minutes after the main chat
> goes idle** (its watchdog `idleStopAfterSeconds`), even while background helpers are still working; that kills them.
> Every drop matched to the second. Fix: while helpers run, the main chat must stay busy (wait on them in the turn,
> posting short progress lines) instead of ending the turn. Not a crash, not memory.

> **20 Nov 2026: v3 status (newest).**
> - Sound is done; CI is green on v3-sound and v3-fw.
> - Screen is far along on the real orrery.h. The fw scaffolding is green (RAM ~10 KB left for composer + screen).
> - **The blocker is the composer:** only orrery.h is pushed (dbda1e8); orrery.c/worlds.c were never saved. It hung twice on `find /` (don't do that).
> - Mark said "go" on 20 Nov. The composer and v3-fw helpers were resumed (composer in 6 small pushed steps; fw merges screen/sound, wires events, then emulator, CPU, demo WAV). Screen and sound helpers are idle; resume screen once orrery.c lands to re-render previews from the real composer.
> - /tmp/orrery-sound WAVs were wiped; regenerate with `firmware/tests/host/sound_test.sh` on v3-sound.

> **16 Nov 2026, later: v3 "ORRERY" UNDER WAY (newest; read this first).** Mark found v2 boring too and gave FULL
> CREATIVE CONTROL ("wow me"). v3 = a solar system that plays a whole piece: sun pad + voice-led progressions, planets as
> phasing arpeggios, moon bass, comet melodies, form (sections), conjunction FLARES, keys re-harmonize / canon, 8 worlds,
> multi-timbral sound with drums + stereo, a 3-D orrery screen. Spec: `plan/v3-orrery.md`. v2 kept: tag `v2-bounce-mvp`.
> Work branch **`v3-orrery`** (main folder checked out on it). Four helpers, worktrees in /Users/mgworkm4/Documents/murm-wt/:
> `v3-composer` (firmware/app/orrery/; log plan/v3-log-composer.md), `v3-sound` (firmware/app/dsp/ multi-timbral + drums
> + worlds_sound; log plan/v3-log-sound.md), `v3-screen` (firmware/app/orrery_screen.c + host PNG previews; log
> plan/v3-log-screen.md), `v3-fw` (app.c integration, CI dev-v3-fw, emulator, CPU, demo WAV; log plan/v3-log-fw.md).
> After a drop: read each log on its branch, resume each helper from its log (don't restart), merge all into v3-orrery.
> MVP done = plan/v3-orrery.md "Done means"; then give Mark the emulator steps + the demo WAV.

> **16 Nov 2026: v2 MVP READY FOR MARK TO TEST (read this first).** Mark wasn't happy with v1 (cheap bells, no synth
> editing, stiff notes). New direction: **Murmuration 2, bouncing notes** (Tombola / Bouncy Notes feel) on **Mighty Arp's
> synth engine** (Nick Culbertson, MPL-2.0). Spec: `plan/v2-bounce.md`. v1 kept: tag `v1-flock`, backup
> `backups/v1-flock-before-v2.backup-20261116-085731.tgz`; `main` untouched (still v1).
> - All work merged on branch **`v2-bounce`** (the main folder is checked out on it). Helper branches v2-engine, v2-fw,
>   v2-browser are finished (logs: plan/v2-log-*.md; worktrees in /Users/mgworkm4/Documents/murm-wt/).
> - Firmware: firmware/ = Mighty Arp fork renamed Murmur (FM-1_6876, saves MUR2), boots in BOUNCE; bounce engine
>   firmware/app/bounce/ (JS twin ui/v2/bounce.js). CI green (run 43902259098); build on pre-release `dev-v2-fw`
>   (and `dev-v2-bounce`). CPU (emulator, GLOBAL page): defaults 18%, busiest 60%. Details: top of firmware/NOTES.md.
>   Screenshots firmware/docs/img/v2-*.png. emulator/my-firmware/murmur.fwsc = the 15:59 build of 16 Nov.
> - Browser: ui/v2/index.html (8 warm sounds, synth tabs, smoke test 31/31). v1's ui/mockup untouched.
> - **Waiting on Mark:** does he like the direction? Plus: SCL/SEL is one button (next scale on the bounce screen,
>   SOUND page elsewhere); HOME a 3rd time = sound list; hold SAVE 0.8 s = clear key balls; SAW PLUCK as default?
> - Not done: per-note pan (Mighty Arp's engine has none), only Mighty Arp's 5 scales, per-wall note editing, more
>   shapes, presets storing bounce settings, manual/README polish, browser settings memory. If Mark approves, merge
>   v2-bounce into main (ask first).

I'm Mark. We're building **Murmuration**, a generative "flocking notes" custom firmware for the M-VAVE FM-1 synth. Please pick up where the last session left off.

**Project folder:** `/Users/mgworkm4/Documents/mark fm firmware` (a git repo)
**GitHub:** https://github.com/gutierrezmark-vibe/murmuration-fm1, PRIVATE, branch `main`, on my personal account. `gh` is signed in to both github.com (gutierrezmark-vibe) and github.pie.apple.com (Apple), so always use `--hostname github.com` or `-R gutierrezmark-vibe/murmuration-fm1`. Don't make the repo public without asking me.

**Read first, in this order:**
1. `plan/game-plan.md`: the concept, decisions, control names, sound design (Voice, Layers, Effects, CPU budget), roadmap and open questions.
2. `firmware/NOTES.md`: the firmware progress log. Then check the latest GitHub Actions run: `gh run list -R gutierrezmark-vibe/murmuration-fm1`.
3. Reference docs as needed:
   - `research/official-sdk.md`
   - `research/community-firmwares.md`
   - `research/generative-engines.md` (§7 is the Murmur engine spec)
   - `emulator/DEV-LOOP.md`
   - `ui/design-concept.md`

**Where things stand (13 Nov 2026):**
- **Done:**
  - research on the official SDK, community firmwares (201 on the Hub) and generative engines
  - listening page: `research/generative-lab/index.html`, the Murmur engine in JS, tested
  - night-sky UI mockup: `ui/mockup/index.html` (looks great; the knob names still need updating to the agreed set)
  - local FM-1 emulator: double-click `emulator/Start Emulator.command`; headless tests passed
- **Decisions:**
  - Fork **AMB-1 on fm1-base** (Charles Vestal, MPL-2.0), not M-VAVE's sealed official engine.
  - The picture is a **sky**, not a pond (ZEN-1 already has a pond).
  - Knobs: KNOB1 Settle, KNOB2 Slip, KNOB3 Grow, KNOB4 Wind, SELECT Harmony, PRESETS Seed, ALGORITHM Birds, GLO+KNOB1 Altitude.
  - FX button = effects page; **hold FX = Scatter**.
  - Builds run on GitHub Actions via the shared builder `zvenson/fm1-build`, because a local build on this Mac is blocked (no Docker, and `pkgman.jieliapp.com` / `gitee.com` are blocked).
- **Firmware pipeline: DONE (13 Nov, second session).** Details in `firmware/NOTES.md`.
  - **Step A:** AMB-1 forked into `firmware/` as Murmur (own ID FM-1_6876, own save tag), fm1-base pinned to AMB-1's commit.
    `.github/workflows/firmware.yml` builds `murmur.fwsc` on every push (~2-3 min) and runs all tests.
    Not the shared fm1-build workflow: its signing step only works on public repos. Use it for public releases later.
  - **Getting a build onto this Mac:** artifact downloads are blocked here, so each main build is also posted to a
    private rolling pre-release "dev": `gh release download dev -R gutierrezmark-vibe/murmuration-fm1 -D /tmp/murmur-dl`,
    then copy `murmur.fwsc` into `emulator/my-firmware/`.
  - **Step B:** the Murmur engine in C (`firmware/app/murmur/`), checked note for note against the JS twin
    (`firmware/tests/host/murmur_compare.sh`). The flock rings AMB-1's bells; pad, bass, pulse, echo and reverb are AMB-1's.
    Sky page (HOME): Settle, Slip, Grow, Wind. Birds page (ARP): Level, Birds, Altitude, Harmony. Hold FX = Scatter.
    The screen shows a night-sky panel with the birds, the dawn line and the constellation.
  - **Emulator:** it plays; Wander, Flock, Motif and Scatter all show up. **CPU: 36% at defaults, about 40% at the
    busiest settings** (AMB-1 alone: 25%). The budget is fine, but needs confirming on the real FM-1.
  - Still to do on the firmware: the agreed panel map (ALGORITHM = Birds, SELECT = Harmony, PRESETS = Seed,
    GLO+KNOB1 = Altitude), the flock following custom key scales, MIDI clock for the flock, Ground/Wingbeats, Mood link.
- **Third session (13 Nov): browser version, device screen and the open firmware items: DONE**, all merged into main.
  - **Browser version** (`ui/mockup/index.html`, open from Finder): runs the real JS engine (the firmware's twin), agreed names,
    Sky/Birds/Voice/Layers/Effects pages, Starling/Heron/Fireflies, Hold, Scatter, a drawn FM-1 showing the new screen.
    Test: `node ui/mockup/tests/smoke.mjs`. Served by `emulator/serve.py` at `/ui/mockup/index.html` it adds a Real firmware toggle (untested).
  - **Device screen** (`firmware/app/ui.c`): night-sky theme on every page, state colours, constellation, pop-ups. Log:
    `firmware/docs/DEVICE-UI-LOG.md`, screenshots `firmware/docs/img/murmur-*.png`.
  - **Firmware features:** 8 presets on PRESETS (plan/presets.md), ALGO = Birds, SELECT = Harmony, GLO+K1 = Altitude, SCL = next
    scale, REC = hold motif, HOME+REC = freeze, HOME again = Tide page, key scales followed exactly, MIDI clock drives the flock,
    Ground bass on the motif, Wingbeats from the flock's notes, Mood knob. CPU 38-41% (emulator). Details: `firmware/NOTES.md`.
  - **For Mark to decide:** Starling/Fireflies never reach Motif (Settle under 60); added key notes only sound above ~72% Harmony;
    HOME+REC for Freeze and HOME-again for Tide OK? Pad/Bass/Pulse pages show the sky, not their own layer yet.
  - Branch builds: every branch builds and posts `dev-<branch>` with `screens.zip` (simulator screenshots).
- **My FM-1 arrives next week.** Before it does, I'd like a Murmur `.fwsc` that plays in the emulator, and a measured CPU budget.

**Next up after the firmware pipeline:**
1. Update the UI mockup to the agreed knob names and the Voice, Layers and Effects pages, and fix the birds bunching on the right edge.
2. Roadmap phase 1: tune the listening page by ear with me, and make 3 presets.
3. Add the sound sections: a Voice page, Ground bass and Wingbeats percussion (Del Rio, MPL-2.0, is a donor), and effects (Sky reverb, Echo, Shimmer, Gust).

**How I like to work:**
- Plain, casual language; I'm not a developer.
- Write one short line before each long step, and say when it's done.
- Make a timestamped backup before overwriting files.
- Sessions here have dropped every few minutes, apparently after sandbox approvals. Have every agent save progress to disk after each small step.
