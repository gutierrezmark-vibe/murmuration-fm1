# Handoff prompt: paste this into a new chat

I'm Mark. We're building **Murmuration**, a generative "flocking notes" custom firmware for the M-VAVE FM-1 synth. Please pick up where the last session left off.

**Project folder:** `/Users/mgworkm4/Documents/mark fm firmware` (a git repo)
**GitHub:** https://github.com/gutierrezmark-vibe/murmuration-fm1, PRIVATE, branch `main`, on my personal account. `gh` is signed in to both github.com (gutierrezmark-vibe) and github.pie.apple.com (Apple), so always use `--hostname github.com` or `-R gutierrezmark-vibe/murmuration-fm1`. Don't make the repo public without asking me.

**Read first, in this order:**
1. `plan/game-plan.md`: the concept, decisions, control names, sound design (Voice, Layers, Effects, CPU budget), roadmap and open questions.
2. `firmware/NOTES.md`: the firmware agent's progress log, if it exists. Then check the latest GitHub Actions run: `gh run list -R gutierrezmark-vibe/murmuration-fm1`.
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
- **In progress when the session ended:** a "Firmware Pipeline" agent was doing:
  - **Step A:** copy AMB-1 into `firmware/` as "murmur" with its own firmware identity, add `.github/workflows/firmware.yml` to build `murmur.fwsc` on every push, then test it with `emulator/tools/listen.mjs`.
  - **Step B:** port the Murmur engine to C (`firmware/app/murmur/`), checked against the JS engine, and swap it in for AMB-1's music brain, keeping AMB-1's voices, reverb and echo.
  - **It stopped early, during Step A.** AMB-1's files are copied into `firmware/` but **not committed**, and `firmware/NOTES.md` doesn't exist yet.
  - The fm1-base submodule (`firmware/base`, plus `.gitmodules`) did get committed and pushed. Re-check that it's pinned to the commit AMB-1 uses (`git -C vendor/community/fm1-amb submodule status`).
  - The workflow and the rename to "murmur" haven't been done yet.
  - Resume Step A from there.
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
