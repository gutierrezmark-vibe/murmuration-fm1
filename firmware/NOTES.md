# Firmware progress log (Murmur, forked from AMB-1)

## 13 Nov 2026
- Step A
  - AMB-1 (charlesvestal/fm1-amb da0047d) copied into firmware/; exact match checked with diff.
  - fm1-base submodule pinned to 3ae2a65 (AMB-1's pin; the earlier commit had c8e0599 by mistake). felucca-bsp at f878800, as fm1-base links.
  - Renamed: fm1.toml name "Murmur" -> murmur.fwsc, title "Murmuration", id_prefix FM-1_6876 (unused on the Hub), USB names, APP_NAME "MURMUR", firmware.json, test paths.
  - Backup before rename: backups/firmware-before-rename.backup-20261113-072900.tgz
  - CI: .github/workflows/firmware.yml builds on every push (artifact "murmur-fwsc"). Not the shared fm1-build workflow: its attestation step fails on private personal repos. Use fm1-build@v1 for public releases later.
  - Local builds blocked: PyPI (Pillow), pkgman.jieliapp.com, gitee.com. Host build needs Pillow too.
