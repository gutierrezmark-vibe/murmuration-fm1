# v2 bounce engine log

- 2026-11-16 09:02 API header firmware/app/bounce/bounce.h + JS stub ui/v2/bounce.js pushed. Next: bounce.c implementation.
- 2026-11-16 09:06 bounce.c implemented; C host test (firmware/tests/host/bounce_test.{c,sh}) all PASS. Defaults 5.1 notes/s (3 balls), velocity 36..106 mean 55; host step 0.15 us (8 balls x 8 walls). Cap rule taken literally: with BALLS=3 at most 5 key balls. Next: JS twin + node test.
