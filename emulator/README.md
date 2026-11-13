# FM-1 emulator (on this Mac)

This folder runs a pretend M-VAVE FM-1 inside Safari, so we can hear firmware without the real
synth. It's Joakim Eriksson's FM-1 emulator (https://joakimeriksson.github.io/fm1-emu/), copied
here so it runs on your own Mac.

## Start it
1. Double-click **Start Emulator.command**.
2. A Terminal window opens, then Safari opens on the emulator page.
3. Click **Start** on the page (Safari only plays sound after a click).
4. Play it with the computer keyboard: the letters **A W S E D F T G Y H U J K O L P ; '** are the
   piano keys, **Z / X** move the octave down / up, **Space** is PLAY, **R** is REC, the number keys
   are the panel buttons, and the arrow keys and **, .** turn the knobs. You can also click and drag
   on the picture of the synth.

Keep the Terminal window open while you play. Close it to stop the emulator.
If macOS says the file "can't be opened", right-click it, choose **Open**, then **Open** again (needed only once).

## Pick a firmware
Use the firmware menu at the top of the page. It lists the community firmwares (Felucca, x0x, AISLING
and 150 more). Each one downloads from its author's site the first time you start it, so you need to
be online for that.

## Play our own firmware (Murmur)
- Put the firmware file (a **.fwsc** file) in the **my-firmware** folder here, then reload the page.
  It shows up at the top of the menu with a star, e.g. "* murmur".
- If it's called `murmur.fwsc`, Start Emulator opens it right away.
- Each new build gets a new code after its name (like "build 1a2b3c4d"), so you never hear an old copy.
- Or click **Open .fwsc…** on the page, or drag a .fwsc file onto the synth picture.

## Good to know
- Settings and patches you save in a firmware stay in Safari between visits. **Save & backup**
  on the page can export them to a file.
- If the sound crackles, pick a lower clock (MHz) in the menu or close Safari's developer tools.
- Nothing here is reachable from other computers: it only listens on this Mac (127.0.0.1).

## What's in this folder
| Item | What it is |
|---|---|
| Start Emulator.command | Double-click to start |
| site/ | The emulator web page (a copy of Joakim's site, version 0.4.0, 11 Nov 2026) |
| my-firmware/ | Put our own .fwsc builds (and test scripts) here |
| serve.py | The small local web server that Start Emulator runs |
| tools/ | Checks that run without a browser (for the developers) |
| test-packages/ | A few community firmwares for testing |
| DEV-LOOP.md | How we go from code to hearing Murmur (for the developers) |
| NOTES.md | Working notes |
