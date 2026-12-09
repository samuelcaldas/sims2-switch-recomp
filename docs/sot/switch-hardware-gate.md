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
`--ini-set SECTION.KEY=VALUE` (repeatable) stages the kit's `sims2.ini` with keys of the default ini changed, e.g.
`--ini-set debug.audio=false --ini-set debug.frame_profile=true` (audio off; the port's own `[s2r-frame]` and `[s2r-gl-time]`
slow-frame logs on). An unknown section, key or an odd value stops with exit 2 before anything is staged. The staged ini
is what `MANIFEST.sha256` covers, but `tools/update_switch_sd.ps1` never overwrites an existing `sims2.ini` on the SD
card: copy the kit's `sims2.ini` over it, or edit the same keys by hand.
Verify `MANIFEST.sha256` (`grep -v '^#' MANIFEST.sha256 | sha256sum -c -`) and `strings .../sims2_m3.nro | grep -F SIMS2_SWITCH_BUILD`.

## Optional 440 Hz Tone Test on Console (`[debug] tone = true`)
1. Edit `sdmc:/switch/sims2/sims2.ini` and set `tone = true` under `[debug]` (remember to set it back to `false` afterwards).
2. Launch `sims2_m3.nro` from hbmenu and record the launch mode (Title Takeover or Applet Mode; no `game.zip` required for this check).
3. **Expected:** ~2–4 s of a steady 440 Hz tone on speakers/headphones, then clean exit to hbmenu.
4. **Record in `docs/sot/switch-hardware-gate-results.md`:** whether the tone was audible, approximate duration, any glitches/clicks, and `sims2-log.txt` (`SIMS2_SWITCH_BUILD` / `SIMS2_SWITCH_TONE_DONE`).

## Optional CodeMemory Probe on Console (`[debug] cm_probe = true`)
1. Edit `sdmc:/switch/sims2/sims2.ini` and set `[debug]` `log = true` and `cm_probe = true` (no `game.zip` required).
2. Launch `sims2_m3.nro` from hbmenu, record the launch mode (Title Takeover or Applet Mode), and wait for clean exit to hbmenu.
3. Collect logs via `python3 tools/collect_hw_logs.py --sd <mounted_sd_root>` (prints every `SIMS2_CM_PROBE_*` line under `CM_PROBE:` from `sims2-log.txt`) and record the output in `docs/sot/switch-hw-run-20261205.md`.
   Owner-side update of the SD folder from the verified kit: `tools/update_switch_sd.ps1 [-Phase probe|game]` (never uses the shared `build/switch/m3`, verifies each file against the kit `MANIFEST.sha256`, never touches `game/`, `userdata/` or an existing `sims2.ini`; tested by `tools/check_update_switch_sd.py`).
4. **Restore normal game boot:** edit `sdmc:/switch/sims2/sims2.ini` back to `cm_probe = false`, then launch `sims2_m3.nro` to run the game.
4. **How to interpret each line (record raw values; do not infer conclusions before collecting):**
   - `SIMS2_CM_PROBE_2M count=N result=0x...`: creates up to 32 consecutive 2 MiB `svcCreateCodeMemory` objects (without mapping) and closes them; shows whether a live-object count limit triggers on `svcCreateCodeMemory` alone.
   - `SIMS2_CM_PROBE_MAP count=N op=<syscall> result=0x...`: creates and maps (`virtmemFindCodeMemory` + `svcControlCodeMemory(MapOwner, Perm_Rw)`) up to 32 consecutive 2 MiB chunks, then unmaps and closes them; `op` identifies which call failed (or `none` if all 32 succeeded).
   - `SIMS2_CM_PROBE_20M size=0x1400000 result=0x...` and `SIMS2_CM_PROBE_64M size=0x4000000 result=0x...`: single-object `svcCreateCodeMemory` at 20 MiB and 64 MiB; shows whether a single larger object succeeds where multiple 2 MiB objects fail.
   - `SIMS2_CM_PROBE_PARTIAL op=<syscall> size=0xf000 result=0x...`: single `0xF000`-byte `svcCreateCodeMemory` + `MapOwner` (unmapped and closed); shows whether a non-2 MiB partial chunk fails on its own.
   - `SIMS2_CM_PROBE_DONE`: all probe phases finished.

### Rodada 3 Probe Spec (64 MiB Chunk & Large-Object `MapOwner` — Design Only, No Code)

Purpose: decide on hardware whether `svcControlCodeMemory(MapOwner)` works on large single objects (`64`, `128`, `256 MiB`: `create` + `map` + `unmap`) and what the largest working per-object size and simultaneous `64 MiB` live count are (record raw values; do not draw conclusions in advance).

1. **Exact log lines to emit (`sims2-log.txt`):**
   - `SIMS2_CM_PROBE_LARGE size=0x<hex> stage=<create|find|map|unmap|ok> result=0x<hex>`
     - Run one object at a time for `0x4000000` (`64 MiB`), `0x8000000` (`128 MiB`), and `0x10000000` (`256 MiB`): `svcCreateCodeMemory` (`create`) -> ASLR/window lookup (`find`) -> `svcControlCodeMemory(MapOwner, Perm_Rw)` (`map`) -> `svcControlCodeMemory(UnmapOwner, 0)` (`unmap`) -> `svcCloseHandle`. Emit `stage=ok result=0x0` if all stages succeed, or the failing `stage` and raw `result`.
   - `SIMS2_CM_PROBE_64M_MULTI count=<n> stage=<create|find|map|unmap|ok> result=0x<hex>`
     - Create and `MapOwner`-map consecutive `64 MiB` (`0x4000000`) objects up to `10` (or until failure), then unmap and close all live objects. `count` is how many objects completed `create+map` before stopping.
   - `SIMS2_CM_PROBE_R3_DONE`
2. **How to interpret each result:**
   - `SIMS2_CM_PROBE_LARGE size=0x<hex> stage=ok result=0x0`: `create + MapOwner + UnmapOwner` succeeded at that size; the highest `size` with `stage=ok` is the largest verified per-object size among `64 / 128 / 256 MiB`.
   - `SIMS2_CM_PROBE_LARGE size=0x<hex> stage=<create|find|map|unmap> result=0x<nonzero>`: identifies the exact failing step (`svcCreateCodeMemory`, VA placement, `MapOwner`, or `UnmapOwner`) and raw Horizon `Result` at that size.
   - `SIMS2_CM_PROBE_64M_MULTI count=<n> stage=ok result=0x0`: `<n>` simultaneous `64 MiB` objects (`<n> * 64 MiB` total) succeeded `create+map+unmap`; if `stage != ok`, `<n>` is the live count reached before `result=0x<nonzero>` at `stage`.

## Collecting Logs After Console Run (`tools/collect_hw_logs.py`)
After running on the console, mount the SD card and collect logs + NRO SHA-256 into `tmp/switch-hw-logs/hw-run-<timestamp>`:
```bash
python3 tools/collect_hw_logs.py --sd /media/<USER>/<SD_LABEL>
```
Copies `sims2-log.old.txt`, `sims2-log.txt`, `sims2-log.prev.old.txt`, `sims2-log.prev.txt`, `sims2.log`, and `sims2-status.txt` (if present; the launcher log rolls, see `docs/sot/switch.md`, "SDMC File Log"), any Atmosphere fatal report
(`atmosphere/fatal_errors/report_*.bin`, `atmosphere/fatal_reports/*.log`) and writes `nro.sha256`. It prints `GUARD:`, `FATAL:` and
`READING:` lines for the IPC buffer guard (see `docs/sot/switch.md`, "IPC buffer guard").

## 6. Owner Checklist for Next Console Run

0. Verify the staged kit before copying to the SD card: `python3 tools/check_hw_kit_ready.py --kit build/switch-hw-kit/switch/sims2` (validates against the kit's own `MANIFEST.sha256` by default; `build/switch/m3/` is shared across worktree/agent builds and is NOT a reliable reference—pass `--nro <path>` only to compare against an explicit NRO).
1. Stage the current kit with `python3 tools/package_switch_sdcard.py --nro <explicit_nro_path> --out <staging>`.
2. Copy `sims2_m3.nro` and `MANIFEST.sha256` from `<staging>/switch/sims2/` to `sdmc:/switch/sims2/` on the exFAT SD card.
3. Verify the `sims2_m3.nro` SHA-256 on the SD card matches `MANIFEST.sha256`.
4. Confirm `sdmc:/switch/sims2/sims2.ini` has `[debug] log = true`.
5. Launch `sims2_m3.nro` from hbmenu and write down HOW you launched it (Title Takeover holding `R` on a game, or Applet Mode via the album): the launch mode is a field of the results file and the memory available to the NRO may differ between the two (hypothesis, not measured).
6. Observe on-screen status or wait for exit/freeze, then safely unmount the SD card.
7. Run `python3 tools/collect_hw_logs.py --sd <mounted_sd_root>` to collect `sims2-log.old.txt`, `sims2-log.txt`, `sims2-log.prev.old.txt`, `sims2-log.prev.txt`, `sims2.log` and `sims2-status.txt` (those that exist), any Atmosphere fatal report, a 5-line summary and the `GUARD:`/`FATAL:`/`READING:` lines.
8. Send the collected `tmp/switch-hw-logs/hw-run-*/` folder (never keys or game data) and fill in `docs/sot/switch-hardware-gate-results.md`.

### Log Markers (`SIMS2_SWITCH_*`)

| Marker | Meaning |
| --- | --- |
| `BUILD` | `SIMS2_SWITCH_BUILD`: build SHA, dirty flag, build time (commit date) and kind. |
| `MEM` | `SIMS2_SWITCH_MEM`: process memory total/used and the memory resource limit/current (bytes) read at startup. |
| `SVC_FAIL` | `SVC_FAIL ...` lines from the memory shim: failing call, errno or raw `result=0x...`, chunk address, live chunks, budget and free chunks. |
| `TONE` | `SIMS2_SWITCH_TONE_DONE`, printed after the optional `[debug] tone = true` 440 Hz test finishes. |
| `CM_PROBE` | `SIMS2_CM_PROBE_2M`, `SIMS2_CM_PROBE_MAP`, `SIMS2_CM_PROBE_20M`, `SIMS2_CM_PROBE_64M`, `SIMS2_CM_PROBE_PARTIAL`, `SIMS2_CM_PROBE_DONE` from `[debug] cm_probe = true`. |
