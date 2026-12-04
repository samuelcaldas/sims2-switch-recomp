---
name: test-queue
description: Run slow project jobs (Docker builds, Ryujinx emulator runs, check suites) through the test queue and read pre-processed results. Use whenever you would otherwise run docker build, the emulator, check_switch_all.py or other long checks yourself.
---

# test-queue

All slow or resource-hungry jobs go through `python3 tools/tq.py`. Never run Docker builds or the emulator
directly: the queue serializes them, caches identical runs and keeps raw logs out of your context.

## When to use

- Building an NRO, compiling generated sources or the runtime (`build_nro`, `build_generated`, `build_runtime`).
- Running an NRO in the emulator and checking a marker (`emulator`).
- Running a check script (`check`), the whole Switch suite (`check_all`) or the docs check (`docs_check`).

## How

1. `python3 tools/tq.py ensure-daemon`
2. `python3 tools/tq.py submit KIND --arg KEY=VALUE ...` prints `{"id","state","cached"}`.
3. `python3 tools/tq.py wait ID --timeout 300`; if it exits 3 with reason `wait-timeout`, call it again.
   For long jobs delegate to the `test-queue` subagent instead of waiting in your own context.
4. Read the JSON `summary` first. Only on `fail` or `not_run` read `python3 tools/tq.py logs ID --tail 40`.

Exit codes of `wait`/`result`: 0 pass, 1 fail, 3 not_run or wait timeout, 2 unknown id.

## Reporting

Quote `verdict`, `exit_code`, `reason` and the `git` block (head, tree, dirty, diff_sha256). Never paste raw
logs. Emulator results are EMULATOR-ONLY; Switch is a spike and not playable; `not_run` is never a pass.
`cached:true` means the same tree already produced this result (use `--no-cache` to rerun).

## Secrets

Never read, print or copy key files or game data. Aliases are configured by the user in
`build/queue/config.json` or env `TQ_KEYS_DIR`.

Contract: `docs/sot/test-queue.md`.
