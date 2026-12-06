# Console runs 2026-12-06 (collected folders, owner-run)

Both runs: physical console, NRO opened as a title replacement (full RAM, per the owner), files copied back through MTP by
the owner's helper session. The verdict on every row is the owner's; this page records what the logs and screenshots show.
Evidence lives in `tmp/switch-hw-logs/` (git-ignored, local only). Firmware, model and Atmosphere version were not reported.

| | Run A | Run B |
| :--- | :--- | :--- |
| Folder | `hw-run-20261206-125022/` | `hw-run-20261206-1345/` |
| NRO build (`SIMS2_SWITCH_BUILD`) | `2ae082b` (first NRO with the IPC buffer guard, [switch.md](switch.md#ipc-buffer-guard)) | `13d875c` (`dirty=1` as recorded by the build; adds the block-cache fix E10) |
| `sims2.ini` | read ok, `unknown=0 invalid=0`; `[debug] audio=false frame_profile=true frame_stats=true` | read ok, `unknown=0 invalid=0` |
| Length of the log | 254 heartbeats (about 4.5 min) | 862 heartbeats |
| IPC guard counters (last line) | `bounced=114182 bytes=519796348 refused=0` | `bounced=340529 bytes=2152007570 refused=0` |
| New file in `atmosphere/fatal_errors` | none | none |
| Screen reached | splash ("The Sims 2 (c) 2004-2025 Electronic Arts Inc.", owner screenshot 12:46:53) | neighbourhood selection screen (owner screenshot 13:39:27, `Escolha uma Vizinhanca para Jogar`) |
| `sims2-status.txt` | absent | absent |

Summary of evidence (from the logs above; NOT gameplay, performance or compatibility claims):

- **No Atmosphere fatal screen in either run** with the IPC guard NRO. The guard bounced IPC buffers (the large counts) and
  refused none. Earlier console runs ended in the `ams.mitm` abort. Hardware verdict: the owner's.
- **E10 confirmed on the console (Run B).** `[files] block cache: sdmc:/switch/sims2/userdata/Temp/TS2Legacy/settings.dat
  is written through its writer's descriptor (reopening it failed: I/O error)`: Horizon refused the second write open that
  the cache used for write-back, and `wcache` appears in `[iostat]` afterwards. Run A, which did not have the
  fallback, showed no `wcache` in `[iostat]` and 400-930 writes per 2 s (about 4.4 KB each) for 140+ s. See
  [emulator-errors-todo.md](emulator-errors-todo.md) (E10).
- **Start-up is long and mostly not rendering.** Run B: `[loading] startup screen 410.4 s: 414 frames`; a 21.3 s frame
  (GL about 113 ms) and a 291.1 s frame (GL about 41 ms); 51 two-second `[iostat]` periods with 97.6 s inside file copies.
  Run A: first frame, then a 21.3 s frame, then about 88 s of copies, then the small-write phase. See
  [switch-cpu-cores.md](switch-cpu-cores.md).
- **Frame rate on the selection screen (Run B):** `[gl] frame 13574: 27.2 fps; per frame 36.8 ms wall ... (28.7 ms waited)`;
  last line `frame 13857: 27.2 fps`, 51 draws a frame. Audio was off (`[debug] audio=false`), so nothing is said about sound.
- **No control worked (owner, Run B).** The log has 16 lines `[touch-query] zero ... wait=116 ms=500 done=0`: the touches
  reached the game but every "what is under the finger" query timed out after 500 ms, because the recogniser ran inside
  `d3d_present` on the game thread that has to answer it. Fixed in branch `input-thread` (input pump thread, pad pointer
  in handheld; mouse and keyboard being added). UNVERIFIED on the console until the owner runs it.

Open after these runs: whether the start-up copy is needed on every start; what the other ~190 s of the 291 s frame is;
why the render side takes about 78% of the frame at the selection screen; input on the console after the fix.
