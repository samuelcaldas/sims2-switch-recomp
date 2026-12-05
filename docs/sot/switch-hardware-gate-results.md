# Switch Hardware Gate Results (Owner Template)

- **Status:** `PENDING OWNER` (UNVERIFIED)

Fill in after running `docs/sot/switch-hardware-gate.md` on real hardware:

| Field | Value |
| --- | --- |
| Date | `<YYYY-MM-DD>` |
| Console Model | `<Switch / Switch Lite / OLED>` |
| Horizon OS (Firmware) | `<e.g. 19.0.1>` |
| Atmosphere Version | `<e.g. 1.8.0>` |
| Launch Mode | `<Title Takeover (must NOT be Applet)>` |
| NRO SHA-256 | `<from MANIFEST.sha256>` |
| Result | `<PASS / FAIL>` |
| Markers Observed | `<e.g. SIMS2_SWITCH_FIRST_PRESENT frame=1>` |
| Crash Dump / Notes | `<none or path/summary>` |

## Console Run

- **Source:** logs supplied by the owner, who confirmed they came from the physical console (`tmp/switch-hw-logs/hw-run-20261204-222734/`, git-ignored: `sims2.log`, `sims2-log.txt`, `sims2-log.prev.txt`).
- **Result:** `FAIL` (never reached first present). Model, firmware, Atmosphere, launch mode and NRO build were NOT reported; the NRO predates the runtime marker sink (`sims2-log.txt` holds only `SIMS2_SWITCH_INI`).
- **Observed:** launcher, zip mount (7648 files), registry and 15 packs ran; then `mprotect commit A0000000+0120F000 failed: Not enough space` and `cannot claim A0000000+0120F000 for ...Sims2EP9.exe`, so the EXE image could not be mapped. Open: why the log shows `screen 2780x1264`.
- **Not shown by this run:** rendering, input, audio, performance.
- **Next:** diagnose the ENOMEM in the memory shim (branch `switch-hw-mprotect-enomem`), re-run with a current NRO and record the fields above.
