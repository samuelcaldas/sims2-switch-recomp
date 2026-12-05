# Switch Hardware Gate Run Sheet

- **Status:** `PENDING OWNER` (hardware behaviour is **UNVERIFIED**)
- **Related:** `docs/adr/0003-switch-m2-hardware-gate.md`, `tools/package_switch_sdcard.py`

## 1. Prerequisites

- A homebrew-capable Nintendo Switch / Switch Lite running Atmosphere CFW (requirement stated in ADR 0001/0003; `hipotese, nao medido` — not independently verified on hardware in this repo).
- **exFAT-formatted SD card** (the game data zip is ~13 GB; FAT32 caps a file at 4 GiB, a general filesystem fact; hardware run `nao medido`).
- **Launch mode (Title Takeover vs Applet Mode):** `hipotese, nao medido` — holding `R` on a retail title to enter hbmenu (~3.2 GB RAM) vs Applet Mode (~442 MB RAM) is an unverified homebrew-practice hypothesis (no libnx/Atmosphere doc or hardware RAM measurement exists in this repo). Record whichever launch mode is used.

## 2. SD Card Layout (`sdmc:/switch/sims2/`)

Stage the skeleton with `python3 tools/package_switch_sdcard.py --nro build/switch/m3/sims2_m3.nro --out <staging_dir>`:

```text
sdmc:/switch/sims2/
  sims2_m3.nro
  sims2.ini          (the app's own default with data = zip; keys: [game] [handheld] [docked] [debug])
  README.txt
  MANIFEST.sha256
  game.zip           (private stored ZIP; never committed or redistributed)
  game/
    game.zmi         (ZIP index, built with tools/build_switch_zip_index.py)
  userdata/          (saves / Documents)
  sims2-status.txt   (written by the app when startup validation fails)
```

## 3. Step-by-Step Run Sheet

1. Copy the staged `switch/sims2/` folder to `sdmc:/switch/sims2/` on your exFAT SD card.
2. Copy your private game zip to `sdmc:/switch/sims2/game.zip` and its index to `sdmc:/switch/sims2/game/game.zmi`; place `Sims2EP9.exe` and `ijl15.dll` as `docs/sot/switch.md` (INI startup gate) says.
3. Review `sdmc:/switch/sims2/sims2.ini` (`edition`, `language`, `data`, per-mode profiles). Unknown sections or keys are ignored and reported once.
4. Boot Atmosphere, launch hbmenu (recording whether Title Takeover or Applet Mode was used; memory difference is `hipotese, nao medido`), and run `sims2_m3.nro`.
5. Read `sdmc:/switch/sims2/sims2-status.txt` (startup validation result). The `SIMS2_SWITCH_*` markers (e.g. `SIMS2_SWITCH_FIRST_PRESENT`) go through `svcOutputDebugString`: on hardware, how to read them is UNVERIFIED (no log directory is verified yet).
6. Exit cleanly and record the results in `docs/sot/switch-hardware-gate-results.md`.

## 4. Troubleshooting (all INFERRED; no hardware run)

| Symptom | Likely Cause | Action |
| --- | --- | --- |
| Immediate OOM / allocation failure | Possible insufficient memory (e.g. Applet Mode ~442 MB RAM vs Title Takeover ~3.2 GB RAM: `hipotese, nao medido`; application-mode RAM was observed in emulator only, ADR 0004) | Record launch mode and `SIMS2_SWITCH_MEM`; if launched via Applet Mode, test Title Takeover and compare logs |
| `svcCreateCodeMemory` failure | Kernel/CFW memory reservation or firmware mismatch (`hipotese, nao medido`) | Record `SVC_FAIL` `result=0x...`, firmware + Atmosphere version in results template |
| Handle limit / file open error | Missing `game.zmi` or wrong path in `sims2.ini` | Check `game.zip`, `game/game.zmi` and `data = zip` in `sims2.ini`, then `sims2-status.txt` (INFERRED). |

## 5. Safety & Rollback

- Game files are opened **read-only**; saves are intended to go to `sdmc:/switch/sims2/userdata/` (not verified on hardware).
- Nothing is flashed, no NAND writes occur, and no online features are used.
- To roll back, simply delete `sdmc:/switch/sims2/` from the SD card.

## Automated SD Card Staging (`tools/package_switch_sdcard.py`)
With `--game-zip <ZIP> --include-private`:
1. Generates `game/game.zmi` via `python3 -I tools/build_switch_zip_index.py`.
2. Extracts only `EP9/TSBin/Sims2EP9.exe` and `EP9/TSBin/ijl15.dll` into `game/EP9/TSBin/` and verifies their SHA-256 digests against `switch/launcher/files_check.c` (fails loudly on mismatch).
3. Stages `game.zip` (`--move-zip` renames in-place on the same filesystem instead of copying 13 GB).
4. Writes `MANIFEST.sha256` covering all staged files except `game.zip`, and `README.txt` with the real SD layout.
Verified by `python3 tools/check_switch_hardware_kit.py` (8 tests).

## Updating the SD Card Kit (`build/switch-hw-kit`)
After rebuilding `build/switch/m3/sims2_m3.nro` (without touching `game.zip` or `game/`):
```bash
python3 tools/package_switch_sdcard.py --nro build/switch/m3/sims2_m3.nro --out build/switch-hw-kit
cp -f build/switch-hw-kit/switch/sims2/sims2_m3.nro /media/<USER>/<SD_LABEL>/switch/sims2/sims2_m3.nro
```
Verify `MANIFEST.sha256` (`grep -v '^#' MANIFEST.sha256 | sha256sum -c -`) and `strings .../sims2_m3.nro | grep -F SIMS2_SWITCH_BUILD`.

## Optional 440 Hz Tone Test on Console (`[debug] tone = true`)
1. Edit `sdmc:/switch/sims2/sims2.ini` and set `tone = true` under `[debug]` (remember to set it back to `false` afterwards).
2. Launch `sims2_m3.nro` from hbmenu and record the launch mode (Title Takeover or Applet Mode; no `game.zip` required for this check).
3. **Expected:** ~2–4 s of a steady 440 Hz tone on speakers/headphones, then clean exit to hbmenu.
4. **Record in `docs/sot/switch-hardware-gate-results.md`:** whether the tone was audible, approximate duration, any glitches/clicks, and `sims2-log.txt` (`SIMS2_SWITCH_BUILD` / `SIMS2_SWITCH_TONE_DONE`).

## Collecting Logs After Console Run (`tools/collect_hw_logs.py`)
After running on the console, mount the SD card and collect logs + NRO SHA-256 into `tmp/switch-hw-logs/hw-run-<timestamp>`:
```bash
python3 tools/collect_hw_logs.py --sd /media/<USER>/<SD_LABEL>
```
Copies `sims2-log.txt`, `sims2-log.prev.txt`, `sims2.log`, and `sims2-status.txt` (if present) and writes `nro.sha256`.

## 6. Owner Checklist for Next Console Run (8 Steps)

1. Stage the current kit with `python3 tools/package_switch_sdcard.py --nro build/switch/m3/sims2_m3.nro --out <staging>`.
2. Copy `sims2_m3.nro` and `MANIFEST.sha256` from `<staging>/switch/sims2/` to `sdmc:/switch/sims2/` on the exFAT SD card.
3. Verify the `sims2_m3.nro` SHA-256 on the SD card matches `MANIFEST.sha256`.
4. Confirm `sdmc:/switch/sims2/sims2.ini` has `[debug] log = true`.
5. Launch `sims2_m3.nro` from hbmenu and write down HOW you launched it (Title Takeover holding `R` on a game, or Applet Mode via the album): the launch mode is a field of the results file and the memory available to the NRO may differ between the two (hypothesis, not measured).
6. Observe on-screen status or wait for exit/freeze, then safely unmount the SD card.
7. Run `python3 tools/collect_hw_logs.py --sd <mounted_sd_root>` to collect `sims2-log.txt`, `sims2-log.prev.txt`, `sims2.log` and `sims2-status.txt` (those that exist) and a 5-line summary.
8. Send the collected `tmp/switch-hw-logs/hw-run-*/` folder (never keys or game data) and fill in `docs/sot/switch-hardware-gate-results.md`.

### Log Markers (`SIMS2_SWITCH_*`)

| Marker | Meaning |
| --- | --- |
| `BUILD` | `SIMS2_SWITCH_BUILD`: build SHA, dirty flag, build time (commit date) and kind. |
| `ENV` | `SIMS2_SWITCH_ENV`: `console`, `emulator-or-blanked` or `unknown` (a heuristic from the console serial prefix, see switch-env-detect.md). |
| `MEM` | `SIMS2_SWITCH_MEM`: process memory total/used and the memory resource limit/current (bytes) read at startup. |
| `SVC_FAIL` | `SVC_FAIL ...` lines from the memory shim: failing call, errno or raw `result=0x...`, chunk address, live chunks, budget and free chunks. |
| `TONE` | `SIMS2_SWITCH_TONE_DONE`, printed after the optional `[debug] tone = true` 440 Hz test finishes. |
