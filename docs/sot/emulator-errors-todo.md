# Emulator error to-do list

Source: emulator job `20261206-102625-1b5fe8` (build `b557508`, NRO `5ac3fd66...`, 240 s after `SIMS2_SWITCH_BOOT_OK`,
keys `default`, zip `main`). All findings are EMULATOR-ONLY; none says anything about the console. With the IPC guard there
were 0 `InvalidCurrentMemory` (253 008 before). Severity 0 to 10 (10 blocks the port). Work order set by the owner:
E1, E2, E8 (done), then E3, E4, then E5. E6 and E7 stay open without a date. E9 was found while fixing E2.

| ID | Event (first seen) | Severity | Status | Next step |
|---|---|---|---|---|
| E1 | `[files] write-back of .../Logs/AudioErrors.log at 0 failed: Bad file number` (2:29) | 4 | FIXED | Cause (VERIFIED-SRC): libnx `fcntl()` returns `EOPNOTSUPP` (95) for `F_DUPFD_CLOEXEC`, so the cache's "duplicate" was fd 95; it wrote to whatever that was and then closed it. Fix: on Switch the cache entry reopens the path (`tools/check_readcache_no_fd_dup.py`, RED then GREEN). The line is gone at the same point in jobs `104310-78ca9d` and later. |
| E2 | `SIMS2_SWITCH_AUDIO sink=audout` stops consuming at 0:39, fallback `sink=null result=0x6359`, audout reopened at 1:44 | 4 | FIXED (environment) | Cause (VERIFIED-LOG, EMULATOR-ONLY): Ryujinx fell back to its unpaced Dummy audio backend, which took ~2 400 buffers in 0.7 s and then held them. With `SDL_AUDIODRIVER=dummy` (paced like a device) job `20261206-104738-56cfeb` ran 240 s with no fallback. The reopen at 1:44 is the game closing and opening its output again (44100 to 48000 Hz), not a fault. The watchdog stays as the designed guard. Console audout behaviour is still UNVERIFIED. |
| E3 | `[s2r] shader library .../s2r_shaderlib.bin is missing: every shader is translated on the device` | 1 | ACCEPTED (measured) | The library is an optional cache of device translations. Cost seen: 1 game shader translated in the whole 240 s run (emulator 35.9 ms, first call, plus 360.8 ms to assemble it); on the console the same shader took 0.6 ms (`hw-run-20261206-005609`, VERIFIED-LOG). The game never left the loading screen, so the in-game count is unknown. Building it is not possible here: `tools/build_shaderlib.py` needs bytecode captured on an Android device (`debug.s2.shaderdump`, adb) and the Windows NDK `glslc`, and its output is game-derived and private (`generated/`, never committed). Revisit when the game runs in-game: read `translated on the device ... (N so far)`; if N reaches hundreds, plan a capture. |
| E4 | `[s2r-gl] 0 background program linkers (shared contexts unavailable: programs link on the render thread)` | 3 | TODO | Check whether llvmpipe/Ryujinx cannot share contexts or the port does not request them; only the console can settle it. |
| E5 | 1 to 5 fps, `JIT Cache Region ... exhausted` x3 (up to 2 GB) | 2 | TODO | llvmpipe plus JIT: measure what the port itself costs (CPU per frame, loads) and do not read the emulator fps as console performance. |
| E6 | 11 x `LoadLibrary(api-ms-win-core-*, rasapi32, NVCPL.dll): no such module` | 2 | OPEN | Normal probing of the Windows runtime; only act if one of them turns out to matter. |
| E7 | `GetInfo(value: 0) = InvalidHandle` at 2.4 s | 2 | OPEN | One call at start-up with no visible effect; find the caller if it ever correlates with a failure. |
| E8 | Emulator environment noise: no writable `Ryujinx/Logs`, SDL2/ALSA without device, NPDM missing, `TimeZoneBinary` missing, `Stubbed` AM/Nv/Hid services | 1 | DONE | Runner starts Ryujinx from `/tmp/ryu`; the emulator service sets `SDL_AUDIODRIVER=dummy`. What cannot go away (NPDM of homebrew, `TimeZoneBinary` needs the firmware archive, `Stubbed` services, SDL has no default audio info) is allowlisted in `tools/emulator_log_triage.py` as `ENV-*`. Job `20261206-105438-53729e`: `CLEAN`. |
| E9 | `[files] rename destination directory fsync failed: No such file or directory` (2:27, seen only once E2 was fixed) | 3 | FIXED | Cause (VERIFIED-SRC): libnx `fsdev_open` opens files only, so `open(dir, O_DIRECTORY)` fails on Switch; every rename was logged and counted as not durable (which also blocks `neighborhood_publish`). Switch now skips the directory fsync (`tools/check_switch_files_directory_sync.py`). The line was absent in job `105438-53729e`, but that job may not have reached a rename, so confirm when a save happens. |

## How to refresh

1. `python3 tools/tq.py submit build_runtime --arg target=link --no-cache`, then
   `python3 tools/tq.py submit emulator --no-cache --arg nro=build/switch/m3/sims2_m3.nro --arg marker=SIMS2_SWITCH_BOOT_OK --arg hold_after_marker=240 --arg timeout=300 --arg sdmc=zipmain --arg zip=main --arg log=true --arg screenshot=true`.
2. `python3 tools/emulator_log_triage.py build/queue/logs/<id>.log` reads the complete output of the job log (see
   [test-queue.md](test-queue.md)), lists known items by id and prints every UNKNOWN line; exit 0 means CLEAN.
3. Update this table in the same commit that fixes or reclassifies an item.
