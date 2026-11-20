#!/bin/sh
# The app in fm1-base's host simulator (app/tests/*.txt). fm1-base's own tests: base/tests/run_tests.sh.
#   tests/run_tests.sh
set -u
cd "$(dirname "$0")/.."
B=app/build
OUT=$B/tests
H=$B/host/murmur_host                 # NAME_host: fm1.toml's name in lower case
FAIL=0
mkdir -p "$OUT"
run() {
    name="$1"; shift
    if "$@" > "$OUT/$name.log" 2>&1; then
        echo "  ok   $name"
    else
        echo "  FAIL $name (see $OUT/$name.log)"
        tail -15 "$OUT/$name.log" | sed 's/^/       /'
        FAIL=1
    fi
}
python3 tests/make_sounds_test.py > app/tests/sounds.txt   # every sound, from app.c's list
run host-build sh build.sh --host
run bounce-engine sh tests/host/bounce_test.sh   # the bounce engine alone (app/bounce)
run sound sh tests/host/sound_test.sh quick       # Murmuration 3's multi-part engine and worlds (app/dsp)
run composer sh tests/host/orrery_test.sh         # Murmuration 3's composer alone (app/orrery)
export MURMUR_MA_TESTS=1                  # Mighty Arp's scripts: its defaults, ARP first (app.c ma_tests)
run basic $H app/tests/basic.txt $B/host
run release $H app/tests/release.txt $B/host
run recover $H app/tests/recover.txt $B/host
run sync $H app/tests/sync.txt $B/host
run space $H app/tests/space.txt $B/host
run modes $H app/tests/modes.txt $B/host
run overload $H app/tests/overload.txt $B/host
run fixes $H app/tests/fixes.txt $B/host
run fixes2 $H app/tests/fixes2.txt $B/host
run fixes3 $H app/tests/fixes3.txt $B/host
run filter $H app/tests/filter.txt $B/host
run chords $H app/tests/chords.txt $B/host
run presets $H app/tests/presets.txt $B/host
run userpeek $H app/tests/userpeek.txt $B/host
run seq $H app/tests/seq.txt $B/host
run seq2 $H app/tests/seq2.txt $B/host
run bassfx $H app/tests/bassfx.txt $B/host
run random $H app/tests/random.txt $B/host
run sounds $H app/tests/sounds.txt $B/host
export MURMUR_MA_TESTS=2                  # Murmuration 2's own: as v2 booted (BOUNCE first)
run bounce $H app/tests/bounce.txt $B/host
run bounce_env $H app/tests/bounce_env.txt $B/host
export MURMUR_MA_TESTS=0                  # Murmuration 3's: as it boots (ORRERY)
for t in app/tests/orrery*.txt; do
    [ -f "$t" ] && run "$(basename "$t" .txt)" $H "$t" $B/host
done
exit $FAIL
