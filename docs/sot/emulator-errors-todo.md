# Emulator error to-do list

Source: emulator job `20261206-102625-1b5fe8` (build `b557508`, NRO `5ac3fd66...`, 240 s after `SIMS2_SWITCH_BOOT_OK`,
keys `default`, zip `main`). All findings are EMULATOR-ONLY; none says anything about the console. With the IPC guard there
were 0 `InvalidCurrentMemory` (253 008 before). Severity 0 to 10 (10 blocks the port). Work order set by the owner:
E1, E2, E8, then E3, E4, then E5. E6 and E7 stay open without a date.

| ID | Event (first seen) | Severity | Status | Next step |
|---|---|---|---|---|
| E1 | `[files] write-back of .../Logs/AudioErrors.log at 0 failed: Bad file number` (2:29) | 4 | FIXED (host RED/GREEN; emulator re-run pending) | Cause (VERIFIED-SRC): libnx `fcntl()` returns `EOPNOTSUPP` (95) for `F_DUPFD_CLOEXEC`, so the cache's "duplicate" was fd 95; it wrote to whatever that was and then closed it. Fix: on Switch the cache entry reopens the path (`tools/check_readcache_no_fd_dup.py`). Confirm in the next emulator log. |
| E2 | `SIMS2_SWITCH_AUDIO sink=audout` stops consuming at 0:39, fallback `sink=null result=0x6359`, audout reopened at 1:44 | 4 | TODO | Find why the emulator audout stalls and why the sink is reopened; decide what the game should see (the game logs `AudioErrors.log`, see E1). |
| E3 | `[s2r] shader library .../s2r_shaderlib.bin is missing: every shader is translated on the device` | 3 | TODO | Generate or package the library, or document why it is absent. |
| E4 | `[s2r-gl] 0 background program linkers (shared contexts unavailable: programs link on the render thread)` | 3 | TODO | Check whether llvmpipe/Ryujinx cannot share contexts or the port does not request them; only the console can settle it. |
| E5 | 1 to 5 fps, `JIT Cache Region ... exhausted` x3 (up to 2 GB) | 2 | TODO | llvmpipe plus JIT: measure what the port itself costs (CPU per frame, loads) and do not read the emulator fps as console performance. |
| E6 | 11 x `LoadLibrary(api-ms-win-core-*, rasapi32, NVCPL.dll): no such module` | 2 | OPEN | Normal probing of the Windows runtime; only act if one of them turns out to matter. |
| E7 | `GetInfo(value: 0) = InvalidHandle` at 2.4 s | 2 | OPEN | One call at start-up with no visible effect; find the caller if it ever correlates with a failure. |
| E8 | Emulator environment noise: no writable `Ryujinx/Logs`, SDL2/ALSA without device, NPDM missing, `TimeZoneBinary` missing, `Stubbed` AM/Nv/Hid services | 1 | TODO | Make the runner's container quiet where possible (log dir, dummy audio, firmware-less settings) and add the remaining lines to a documented allowlist so a clean log has no unexplained error. |

## How to refresh

1. `python3 tools/tq.py submit build_runtime --arg target=link --no-cache`, then
   `python3 tools/tq.py submit emulator --no-cache --arg nro=build/switch/m3/sims2_m3.nro --arg marker=SIMS2_SWITCH_BOOT_OK --arg hold_after_marker=240 --arg timeout=300 --arg sdmc=zipmain --arg zip=main --arg log=true --arg screenshot=true`.
2. Read the complete output of the job log (the part after `--- emulator output ---`, see [test-queue.md](test-queue.md)),
   keep lines with level `E`, `W` or `S` and `SIMS2_LOG` lines that name an error.
3. Update this table in the same commit that fixes or reclassifies an item.
