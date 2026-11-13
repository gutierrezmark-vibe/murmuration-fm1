#!/bin/zsh
# Double-click to start the FM-1 emulator and open it in Safari.
# Keep this Terminal window open while you play; close it (or press Control-C) to stop.
cd "$(dirname "$0")"
PORT=8642
if [ -f "my-firmware/murmur.fwsc" ]; then START="/?fw=my-murmur&mhz=240"   # the FM-1's real speed: Murmur needs ~40% of it; else START="/?fw=felucca&mhz=100"; fi
if /usr/bin/curl -s -o /dev/null -m 2 "http://127.0.0.1:$PORT/fm1_web.wasm"; then
  echo "The emulator is already running. Opening Safari..."
  open -a Safari "http://127.0.0.1:$PORT$START"
  exit 0
fi
echo "Starting the FM-1 emulator..."
echo "Your own firmware goes in: $(pwd)/my-firmware  (then reload the page)"
echo "Keep this window open while you play. Close it to stop the emulator."
echo
exec /usr/bin/python3 serve.py --port "$PORT" --open "$START"
