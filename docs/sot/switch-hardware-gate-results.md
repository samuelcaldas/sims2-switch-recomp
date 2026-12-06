# Switch Hardware Gate Results (Owner Template)

- **Status:** `PENDING OWNER` (UNVERIFIED)

Fill in after running `docs/sot/switch-hardware-gate.md` on real hardware:

| Field | Value |
| --- | --- |
| Date | `<YYYY-MM-DD>` |
| Console Model | `<Switch / Switch Lite / OLED>` |
| Horizon OS (Firmware) | `<e.g. 19.0.1>` |
| Atmosphere Version | `<e.g. 1.8.0>` |
| Launch Mode | `<Title Takeover / Applet Mode (record which was used)>` |
| NRO SHA-256 | `<from MANIFEST.sha256>` |
| Result | `<PASS / FAIL>` |
| Markers Observed | `<e.g. SIMS2_SWITCH_FIRST_PRESENT frame=1>` |
| Crash Dump / Notes | `<none or path/summary>` |

## Console Run

> Superseded by later runs: see [switch-hw-run-20261205.md](switch-hw-run-20261205.md) and [switch-hw-run-20261206.md](switch-hw-run-20261206.md) (the latter reached the neighbourhood selection screen). The record below is the first run, kept as history.

- **Source:** logs supplied by the owner, who confirmed they came from the physical console (`tmp/switch-hw-logs/hw-run-20261204-222734/`, git-ignored: `sims2.log`, `sims2-log.txt`, `sims2-log.prev.txt`).
- **Result:** `FAIL` (never reached first present). Model, firmware, Atmosphere, launch mode and NRO build were NOT reported; the NRO predates the runtime marker sink (`sims2-log.txt` holds only `SIMS2_SWITCH_INI`).
- **Observed:** launcher, zip mount (7648 files), registry and 15 packs ran; then `mprotect commit A0000000+0120F000 failed: Not enough space` and `cannot claim A0000000+0120F000 for ...Sims2EP9.exe`, so the EXE image could not be mapped. Open: why the log shows `screen 2780x1264`.
- **Not shown by this run:** rendering, input, audio, performance.
- **Next:** re-run this gate with a current NRO and record the fields above; inspect `SVC_FAIL` lines in the SD log.

## ENOMEM diagnosis (host evidence only)

The failing line in `android/host/memory.c:450` is the reporting site for `guest_protect` →
`guest_mem_commit` → `map_missing_chunks` → `map_chunk` in `switch/platform/guest_mem_switch.c`.
The commit range `0x0120F000`, when chunk-aligned, needs 10 code-memory chunks. The configured pool
and handle budget are 768 MiB / 2 MiB = 384 chunks, so this request alone does not exhaust that
budget. The physical log does not record live/free chunks or the raw Horizon `Result`, so it cannot
establish the actual cause or whether prior mappings had depleted the pool.

The shim now preserves a `map_pages` provider errno and reports the failed chunk, live count, budget
and free count. The libnx adapter mirrors raw `SVC_FAIL ... result=0x...` lines to the marker sink,
which writes `sims2-log.txt` when logging is enabled. Host tests reproduce a fake provider `-EIO`
being incorrectly reported as `ENOMEM` (RED), then verify error propagation, rollback and diagnostic
fields (GREEN). These checks do not establish the physical-console cause or verify this change on
hardware. The idea that Applet Mode has less than 768 MiB available remains an unverified hypothesis.
