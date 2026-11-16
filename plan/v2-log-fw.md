# v2 firmware agent log (branch v2-fw)

- 2026-11-16 09:01 Step 1: firmware/ replaced with Mighty Arp b8a89b7 (all its tracked files; its release.yml kept as firmware/tools/upstream/release.yml for later public releases); fm1-base submodule -> b0976f2 (bsp 5b0879b). v1 NOTES.md and docs/ kept (history). CI workflow adapted (package name from fm1.toml, Mighty Arp's tests/run_tests.sh, screens.zip from app/build/host + tests). Next: CI green, emulator check.
