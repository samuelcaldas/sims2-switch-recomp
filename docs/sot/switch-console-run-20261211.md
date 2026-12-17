# Switch console logs collected on 2026-12-11

This note separates the crash evidence from the later clean-exit run. The two launcher segments in the latest MTP
copy belong to different builds; they must not be read as one process.

## Preserved files

Raw files are kept locally under `tmp/switch-logs-after-run/20261211-console-crash/` (ignored working data):

- `mtp-current/launcher/sims2-log.prev.txt` — 479,758 bytes, build `49924f8`.
- `mtp-current/launcher/sims2-log.txt` — 911,808 bytes, build `428d72d`.
- `mtp-current/userdata/sims2.log` — 2,152,823 bytes.
- `mtp-current/userdata/iotrace.log` — 35,023,406 bytes.
- `mtp-current/atmosphere/crash_reports/01796949115_010089a0197e4000.log` — 81,071 bytes.
- `previous-pull/launcher/sims2-log.exception-segment.txt` — 313,973 bytes; the prior MTP pull's rotated segment
  containing the exception lines below, which was no longer present in the active MTP log pair.
- `previous-pull/userdata/sims2.exception-run.log` and `iotrace.exception-run.log` — the game and I/O logs from that
  earlier pull of the exception run.
- `previous-pull/horizon/crash_reports/*.log` and `previous-pull/horizon/logs/*` — the console crash reports and
  system logs retained by the earlier pull.
- `SHA256SUMS.local` — hashes of every preserved text/log file in both pulls. `previous-pull/SHA256SUMS` is the
  manifest from the earlier MTP collection.

The live MTP transfer completed before the console was shut down. The copied file sizes match the MTP listing. A
read-back comparison could not complete after MTP disconnected, so the local SHA-256 manifest records the captured
bytes without claiming a source-side hash comparison.

## Crash evidence — build `49924f8`

The rotated launcher segment from the earlier pull records:

```text
SIMS2_SWITCH_BUILD sha=49924f8 dirty=0 built=2026-12-10T01:23:54-03:00 kind=m3
SIMS2_SWITCH_EXCEPTION desc=0x101 esr=0x92000005 pc=0x77f641cb4 far=0x277e860678 guest=0x5e860678 lr=0x77f6429dc sp=0x627b79e970 fp=0x627b79e970 base=0x77f1a4000
SIMS2_SWITCH_STOP exception desc=0x101 esr=0x92000005 pc=0x77f641cb4 far=0x277e860678 guest=0x5e860678 lr=0x77f6429dc sp=0x627b79e970 fp=0x627b79e970 base=0x77f1a4000
```

`tools/switch_exception_decode.py` decodes this as a lower-EL data abort on a read, level-1 translation fault, at
guest address `0x5e860678`. The faulting PC and LR relative to the reported module base are `0x49dcb4` and `0x49e9dc`;
the fault address is not near the reported stack pointer. The matching Atmosphère report in the MTP crash-report
collection is `01796949115_010089a0197e4000.log`: `Result 0xCA8 (2168-0006)`, a `User Break` at `sims2_m3 +
0x832daf8`. The report contains the post-handler break; the `SIMS2_SWITCH_EXCEPTION` line contains the original
fault details. The exact `49924f8` link map was not in the preserved staging directories, so the faulting PC is not
symbolized here.

Claude's source-level triage identifies the cause as a heap pointer above 2 GiB, placed in the EXE chunk by the E16
`va_policy`, becoming a positive D3DX handle and then being read as a string. That diagnosis is being corrected on
branch `e17-va-below-2gib`; this note preserves the log evidence and does not change its error table or code.

## Later run — build `428d72d`

The current MTP launcher's `sims2-log.txt` identifies build `428d72d`, built at
`2026-12-11T14:59:01-03:00`. It ends with `SIMS2_SWITCH_STOP guest-exit 0`,
`SIMS2_SWITCH_INPUT thread=stopped`, and `SIMS2_SWITCH_EXIT route=svcExitProcess`. The corresponding game log ends
after 29,294 frames with `ExitProcess(0)` and `process exit 0`. This is a clean-exit observation from the captured
console logs; it is not a gameplay, performance, or general compatibility claim.
