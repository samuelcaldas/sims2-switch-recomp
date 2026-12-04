## Test queue

Slow or resource-hungry jobs (Docker builds, the Ryujinx emulator, check suites) run through one queue
worker. Do not run Docker builds or the emulator yourself. Switch status: spike, not playable; emulator
results are EMULATOR-ONLY; a job that did not run is NOT RUN, never a pass.

CLI (`python3 tools/tq.py`, stdlib only, every command prints one JSON document except `logs`):

- `ensure-daemon` start the worker if it is not running (idempotent).
- `submit KIND [--worktree PATH] [--arg KEY=VALUE ...] [--priority N] [--no-cache] [--wait SECONDS]`
- `wait ID [--timeout SECONDS]` exit 0 pass, 1 fail, 3 not_run or wait timeout, 2 unknown id.
- `status [ID]`, `list [--state S]`, `result ID`, `logs ID [--tail N]`, `cancel ID`, `prune`.

Kinds: `check` (`script=check_x.py`), `check_all` (`require_all=1`), `build_nro` (`source`, `target`,
`output`), `build_generated` (`mode=sample|all|patched`), `build_runtime` (`target=compile|link`),
`emulator` (`nro=build/..`, `marker`, `timeout`, `soak`, `sdmc`, `zip`), `docs_check`.

Rules:

1. Run `ensure-daemon`, then `submit`, then `wait ID --timeout 300`; repeat `wait` while it exits 3 with
   reason `wait-timeout`.
2. Read the JSON `summary` first. Read `logs ID --tail 40` only when the verdict is `fail` or `not_run`.
   Never paste raw logs into a report.
3. Report `verdict`, `exit_code`, `reason` and the `git` block (head, tree, dirty, diff_sha256).
4. `cached:true` means an identical job already ran on the same tree; use `--no-cache` to force a rerun.
5. Never read or print key files or game data; aliases (`keys.default`, `sdmc.<name>`, `zip.<name>`) live in
   `build/queue/config.json` or env `TQ_KEYS_DIR`, owned by the user.

Examples:

    python3 tools/tq.py ensure-daemon
    python3 tools/tq.py submit check --arg script=check_page_pool.py --wait 120
    python3 tools/tq.py submit emulator --arg nro=build/switch/gles/sims2_switch_gles.nro \
        --arg marker=SIMS2_SWITCH_GLES_FRAME_OK --arg timeout=300
    python3 tools/tq.py wait 20261204-101500-ab12cd --timeout 300

Full contract: `docs/sot/test-queue.md`.
