# Switch Hardware Gate Run Sheet

- **Status:** `PENDING OWNER` (hardware behaviour is **UNVERIFIED**)
- **Related:** `docs/adr/0003-switch-m2-hardware-gate.md`, `tools/package_switch_sdcard.py`

## 1. Prerequisites

- A homebrew-capable Nintendo Switch / Switch Lite running Atmosphere CFW (VERIFIED requirement in ADR 0001/0003).
- **exFAT-formatted SD card** (VERIFIED requirement: the game data zip is ~13 GB, exceeding FAT32's 4 GiB per-file limit).
- **Title takeover** launch (hold `R` while launching a retail title to enter hbmenu in full application mode, ~3.2 GB RAM; **never** applet mode, which caps memory at ~442 MB) (VERIFIED in libnx / Atmosphere docs).

## 2. SD Card Layout (`sdmc:/switch/sims2/`)

Stage the skeleton with `python3 tools/package_switch_sdcard.py --nro build/switch/m3/sims2_m3.nro --out <staging_dir>`:

```text
sdmc:/switch/sims2/
  sims2_m3.nro
  sims2.ini          (edited by owner if paths/resolution differ)
  README.txt
  MANIFEST.sha256
  game/
    game.zmi         (ZIP index)
    <game_data>.zip  (private; never committed or redistributed)
  logs/              (runtime logs & sims2-status.txt)
  userdata/          (saves / Documents)
```

## 3. Step-by-Step Run Sheet

1. Copy the staged `switch/sims2/` folder to `sdmc:/switch/sims2/` on your exFAT SD card.
2. Copy your private game zip and `game.zmi` into `sdmc:/switch/sims2/game/`.
3. Review `sdmc:/switch/sims2/sims2.ini` (paths, `width`, `height`).
4. Boot Atmosphere, launch hbmenu via **title takeover** (hold `R` on a game), and run `sims2_m3.nro`.
5. Observe on-screen output / `svcOutputDebugString` / `sdmc:/switch/sims2/logs/sims2-status.txt` for `SIMS2_SWITCH_*` markers (e.g., `SIMS2_SWITCH_FIRST_PRESENT`).
6. Exit cleanly and record the results in `docs/sot/switch-hardware-gate-results.md`.

## 4. Troubleshooting (INFERRED / VERIFIED)

| Symptom | Likely Cause | Action |
| --- | --- | --- |
| Immediate OOM / allocation failure | Launched in Applet Mode (~442 MB RAM) | Re-launch via Title Takeover (~3.2 GB RAM) (VERIFIED). |
| `svcCreateCodeMemory` failure | Kernel/CFW memory reservation or firmware mismatch | Record firmware + Atmosphere version in results template (INFERRED). |
| Handle limit / file open error | Missing `game.zmi` or wrong path in `sims2.ini` | Check `sims2.ini` `[paths]` and `sims2-status.txt` (INFERRED). |

## 5. Safety & Rollback

- Game files are opened **read-only**; saves write only to `sdmc:/switch/sims2/userdata/`.
- Nothing is flashed, no NAND writes occur, and no online features are used.
- To roll back, simply delete `sdmc:/switch/sims2/` from the SD card.
