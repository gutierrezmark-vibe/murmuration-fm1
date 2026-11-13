Hi, I'm Mark. We're finishing **Murmuration**, a generative "flocking notes" firmware for the M-VAVE FM-1 synth, plus its browser version.

Project folder: /Users/mgworkm4/Documents/mark fm firmware
GitHub (private, keep it private unless I say so): https://github.com/gutierrezmark-vibe/murmuration-fm1. Always pass -R gutierrezmark-vibe/murmuration-fm1 to gh.

**Read first:** plan/HANDOFF.md (where things stand, how I like to work), then plan/game-plan.md, firmware/NOTES.md, plan/presets.md and emulator/DEV-LOOP.md.

**Where things stand:** all three workstreams are merged into main and pass their tests:
- The browser version: ui/mockup/index.html, which runs the real JS engine.
- The firmware: firmware/, with the night-sky screen, 8 presets, the agreed dial layout, key scales, hold, MIDI clock, Ground, Wingbeats and Mood. CPU is about 38-41% in the emulator.
- GitHub Actions builds every push. Main posts to the private pre-release "dev"; a branch posts to "dev-<branch>", along with screens.zip (simulator screenshots).

**My decisions** (fill in before sending, or ask me first):
1. Should Starling and Fireflies be able to reach Motif? They need Settle above 60. My answer: ___
2. Notes I add with the keys only sing when Harmony is above about 72%. OK? ___
3. Freeze on HOME + REC, and the Tide page by pressing HOME again on the Sky page. OK? ___
4. My listening notes on the browser version and the emulator: ___

**What's left to finish, in this order:**
1. Apply my decisions and listening notes, then tune the 3 main presets (Starling, Heron, Fireflies) by ear with me. Keep plan/presets.md, the browser and the firmware identical.
2. Browser version:
   - Use the engine's real Hold (MP_HOLD) and key-scale mask (MP_MASK) instead of the stand-ins.
   - Add the extra 5 presets so it matches the firmware's 8.
   - Test the "Real firmware" toggle through emulator/serve.py.
   - Check the Shimmer effect for warbles.
3. Device screen:
   - The Pad, Bass and Pulse pages should show their own layer's activity, not only the sky.
   - Add note names or a pinned-step mark to the motif bars, and EDIT = pin notes with the keys (an engine feature: JS and C twins, keep murmur_compare.sh passing).
   - SEQ = auto-cycle.
4. Sound: the Voice page and the Shimmer and Gust effects on the device (AMB-1's plate and echo exist). Re-measure CPU on the busiest preset; the rule is under 70%.
5. Update ui/design-concept.md to the agreed control names, and refresh the README and the firmware docs/MANUAL.md for Murmuration (keep the AMB-1 / fm1-base credits and the MPL-2.0 notices).
6. Get ready for my real FM-1, which arrives next week:
   - A plain-language checklist: back up my projects, voices and samples; how to flash; how to get back to stock firmware.
   - The safer first test, as an fm1-dock module if that's practical.
   - What the RP2040 rescue dongle is and whether I should have one.
   - Don't flash anything without asking me.
7. Before any public release, ask me first: making the repo public, a release.yml using zvenson/fm1-build@v1 (signed build, "Built from source" badge), and a Firmware Hub listing.

**How to work:**
- Plain, casual language; I'm not a developer.
- Write one short line before each long step, and say when it's done.
- Make a timestamped backup before overwriting files.
- Use parallel sub-agents for separate workstreams, each in its own git worktree or branch for firmware; you merge.
- Sessions here drop often: every agent commits and pushes after each small step, and logs progress to a file.
- After a drop, check what was saved and resume the agents; don't start over.
- No local firmware build on this Mac: PyPI, pkgman.jieliapp.com and gitee.com are blocked. Build through GitHub Actions and download with `gh release download`.
- To preview, use emulator/tools/listen.mjs. Encoder numbers there: SELECT e0, ALGO e1, KNOB1-4 e2-e5, PRESETS e6.
- At the end, give me the two preview links:
  - Browser: file:///Users/mgworkm4/Documents/mark%20fm%20firmware/ui/mockup/index.html
  - Firmware: double-click emulator/Start Emulator.command, which opens http://127.0.0.1:8642/?fw=my-murmur&mhz=240. Copy the newest dev build's murmur.fwsc into emulator/my-firmware/ first.
- Then update plan/HANDOFF.md.
