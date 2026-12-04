---
name: test-queue
description: Run slow project jobs (Docker builds, Ryujinx emulator runs, check suites) through the test queue and read pre-processed results instead of running them inline.
when_to_use: Use whenever you would otherwise run docker build, the emulator, check_switch_all.py or any check that takes more than about a minute.
allowed-tools: Bash(python3 tools/tq.py *)
---

# test-queue

All slow or resource-hungry jobs go through `python3 tools/tq.py`. Never run Docker builds or the emulator
directly: the queue serializes them, caches identical runs and keeps raw logs out of your context. The
worker runs outside the sandbox; you only submit and read files under the main checkout's `build/queue`.

## Steps

1. `python3 tools/tq.py status --line` must say `daemon up`. If it says down or stale, ask the owner to
   start the worker (`python3 tools/tq.py install-service`, or `nohup python3 tools/tq.py daemon &`).
   `ensure-daemon` only works outside a sandbox.
2. `python3 tools/tq.py submit KIND --arg KEY=VALUE ...` prints `{"id","state","cached"}`.
3. Wait without blocking your turn. Either of these:
   - Monitor tool: command `python3 tools/tq.py watch ID --max-seconds 1700` streams one line per state
     change; re-arm it when it expires.
   - Bash with `run_in_background: true` and `python3 tools/tq.py wait ID --timeout 100`, or foreground
     `wait ID --timeout 100` repeated while it exits 3 with reason `wait-timeout` (a foreground Bash call
     is moved to the background after 2 minutes).
4. For long jobs delegate to the `test-queue` subagent: it returns a short triage.
5. Summary first: read the JSON `summary`; read `logs ID --tail 40` only on `fail` or `not_run`.

`wait`/`result` exit codes: 0 pass, 1 fail, 3 not_run or wait timeout, 2 unknown id.

## Reporting (honesty labels)

Quote `verdict`, `exit_code`, `reason` and the `git` block (head, tree, dirty, diff_sha256). Never paste raw
logs. Emulator results are EMULATOR-ONLY; Switch is a spike and not playable; `not_run` is never a pass;
`cached:true` means the same tree already produced this result (`--no-cache` reruns).

## Secrets

Never read, print or copy key files or game data. Aliases live in `build/queue/config.json` or env
`TQ_KEYS_DIR`, owned by the user. Contract: `docs/sot/test-queue.md`.
