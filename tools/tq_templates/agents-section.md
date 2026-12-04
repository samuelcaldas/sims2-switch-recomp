## Test queue

Slow jobs (Docker builds, the Ryujinx emulator, check suites) run through one queue worker. Never run
Docker builds or the emulator yourself. Switch status: spike, not playable; emulator results are
EMULATOR-ONLY; a job that did not run is NOT RUN, never a pass.

- Worker: `python3 tools/tq.py status --line`. If it says down or stale, ask the owner to start it
  outside the sandbox (`python3 tools/tq.py install-service`, or `nohup python3 tools/tq.py daemon &`).
  `ensure-daemon` only helps outside a sandbox: Docker is out of reach inside one.
- Submit: `python3 tools/tq.py submit KIND --arg KEY=VALUE ...` prints the job id. Kinds: `check`,
  `check_all`, `build_nro`, `build_generated`, `build_runtime`, `emulator`, `docs_check`.
- Wait in short stretches: `python3 tools/tq.py wait ID --timeout 100`; repeat while it exits 3 with
  reason `wait-timeout`. Exit 0 pass, 1 fail, 3 not_run or timeout, 2 unknown id.
- Stream instead: `python3 tools/tq.py watch ID` prints one line per state change.
- Read the JSON `summary` first; `logs ID --tail 40` only on fail or not_run. Never paste raw logs.
- Report verdict, exit_code, reason and the `git` block. `cached:true` means the same tree already ran.
- Never read or print key files or game data (aliases live in `build/queue/config.json`).

Contract: `docs/sot/test-queue.md` (section 10: running under each CLI).
