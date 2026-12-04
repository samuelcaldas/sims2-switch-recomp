# Test queue (`tools/tq.py`)

One worker runs the project's slow or resource-hungry jobs (builds, emulator runs, check suites) from a
queue and returns a **pre-processed result**. Developer agents (Claude Code, Codex, Antigravity, humans)
submit jobs and read results; they do not run Docker builds or the emulator themselves. This removes
resource contention (builds are about 13 minutes and 7.6 GB; one emulator run is about 4 GB RSS), avoids
repeated identical runs (results are cached) and keeps raw logs out of agents' context.

Status of everything the queue reports about the Switch port: **spike, not playable**; emulator results
are **EMULATOR-ONLY**; a job that did not run is **NOT RUN**, never a pass.

## 1. Interface (stable contract)

`python3 tools/tq.py <command>` (stdlib Python 3 only). The queue root is `build/queue/` of the **main
checkout** (git-ignored; override with `TQ_ROOT`). Every command prints one JSON document on stdout
(except `logs`), diagnostics go to stderr.

| Command | Meaning | Exit codes |
|---|---|---|
| `ensure-daemon` | Start the worker in the background if it is not running (idempotent). Prints `{"daemon":"started"|"running","pid":N}`. | 0, 2 on failure |
| `daemon` | Run the worker in the foreground (for systemd or `nohup`). | 0 on clean stop |
| `submit KIND [--worktree PATH] [--arg KEY=VALUE ...] [--priority N] [--no-cache] [--wait SECONDS]` | Validate and enqueue a job; prints `{"id":...,"state":"queued"|"done","cached":bool}`. With `--wait` it blocks like `wait`. | 0 accepted, 2 invalid input |
| `wait ID [--timeout SECONDS]` | Block until the job ends; prints the result document. | 0 verdict `pass`, 1 `fail`, 3 `not_run` or wait timeout, 2 unknown id |
| `status [ID]` | One job, or the queue summary (running, queued, counts, daemon pid, load). | 0 |
| `list [--state S] [--limit N]` | Recent jobs, newest first. | 0 |
| `result ID` | The stored result document. | as `wait` |
| `logs ID [--tail N]` | Last N lines of the raw log (default 80). The only command that prints non-JSON. | 0 |
| `cancel ID` | Cancel a queued job, or terminate a running one (process group). | 0 |
| `prune [--days N]` | Delete old logs and results (default 14 days). | 0 |

Job ids are `YYYYMMDD-HHMMSS-<6 hex>`. `--arg` values never contain shell syntax; the worker passes them as
argv elements.

## 2. Job kinds (allowlist; anything else is rejected with exit 2)

| Kind | Args | Resource class | Summary fields in the result |
|---|---|---|---|
| `check` | `script` (a file name matching `tools/check_*.py`) | light | exit code, last 10 lines on fail |
| `check_all` | `require_all` (bool) | light | per-check table `[{name,status,detail}]`, counts, red list |
| `build_nro` | `source`, `target`, `output` (under `build/`) | heavy | NRO path, size, sha256, build seconds |
| `build_generated` | `mode` (`sample`/`all`/`patched`), `jobs` | heavy | object counts, cache hits, seconds, undefined symbols |
| `build_runtime` | `target` | heavy | as `build_nro` |
| `emulator` | `nro`, `marker`, `timeout`, `soak`, `sdmc` (alias), `zip` (alias), `log` | emulator | runner exit code, marker found, milestone digest (section 4), heartbeat count, checksum lines |
| `docs_check` | none | light | `tools/check_switch_docs.py` result |

Resource classes: `heavy` (default 1 at a time), `emulator` (default 1), `light` (default 4). A heavy job and an
emulator job do not run together unless `TQ_ALLOW_OVERLAP=1`. The worker delays starting a heavy job while
the 1-minute load average exceeds `TQ_MAX_LOAD` (default: CPU count), and reports the wait in the result.

## 3. Worktrees, configuration and secrets

- `--worktree` must be the main checkout or a directory under its `.worktrees/` (checked with `realpath`);
  default: the current directory's worktree. Jobs run with that directory as cwd.
- `build/queue/config.json` (git-ignored, created by `ensure-daemon` from defaults, edited by the owner) maps
  **aliases** to paths: `keys.default` (emulator keys directory), `sdmc.<name>` (private game-file directories),
  `zip.<name>` (read-only game-data zip). Job files and logs contain aliases only. **Key contents are never read,
  printed, logged or copied**; only the directory path is passed to the emulator runner as `--keys`.
- Untrusted data rules apply: the worker never extracts the game-data zip and runs no script found inside it.
- The worker never runs a shell line from a job; kinds map to fixed argv lists. `PATH`-relative tools only:
  `python3`, `docker`, `git`.
- Docker context comes from `SIMS2_DOCKER_CONTEXT` (default `docker-dev`). Docker unreachable means verdict
  `not_run` with reason `docker-unreachable`, never `pass`.

## 4. Result document

```json
{"id":"...","kind":"emulator","verdict":"pass|fail|not_run","exit_code":0,
 "reason":"short machine-readable cause","started":"ISO","seconds":123.4,"queued_seconds":5.1,
 "worktree":"...","git":{"head":"sha","tree":"sha","dirty":true,"diff_sha256":"..."},
 "inputs":{"nro_sha256":"..."},"cached":false,"cache_key":"...",
 "summary":{...kind specific...},"log":"build/queue/logs/<id>.log"}
```

Emulator `summary.milestones` is a digest, not the log: first and last `SIMS2_SWITCH_*` line, the
`SIMS2_SWITCH_STOP` line if any, the last `IMPORT`, `HOST_STAGE`, `PROGRESS` and `TRACE` lines, the count of each
tag, `heartbeats`, any `*_OK <checksum>` lines, and the runner's own verdict text. Raw logs stay on disk.

Cache: key = sha256 of kind, normalised args, the worktree's `HEAD^{tree}` hash, the hash of `git diff HEAD`, the
hashes of input files named by the job (NRO, zip alias target size and mtime), and the tool versions listed in
`tools/tq_versions.json`. A cache hit returns the stored result with `cached:true` and the original start time. `--no-cache`
bypasses reading, never writing. `not_run` results are never cached. Emulator results are cached only for
determinism checks the caller asked for with `--arg cache=1` (an emulator run is otherwise always executed).

## 5. Reliability rules

- State is files under `build/queue/{jobs,results,logs,tmp}`; writes are atomic (temp file plus rename) and the
  queue is protected by `fcntl.flock`. The worker survives restarts: jobs found `running` with a dead process
  become `fail` with reason `worker-restarted`.
- Per-job wall limit: `timeout` arg or the kind's default (build 3600 s, emulator 900 s, check 1800 s); on expiry
  the process group is terminated and the verdict is `fail` with reason `timeout`.
- Containers started by a job are named `tq-<id>` and removed on any exit; the worker never stops containers it
  did not start.
- Idempotence: submitting the same job twice returns the cached result or queues a second run; neither corrupts
  state.
- Logs are bounded (default 50 MB each; truncation noted in the result).

## 6. Who uses it, and how

- **Claude Code**: skill `test-queue` and subagent `test-queue` (local files, see section 7).
- **Codex** and **Antigravity**: the same CLI; the protocol is in the local `AGENTS.md` and `GEMINI.md` and in
  this document. Prompt files in `tmp/agent-prompts/` tell them to submit jobs instead of running Docker.
- Rules for every agent: submit, `wait`, read the JSON `summary` first and the log tail only if the verdict is
  `fail` or `not_run`; never paste raw logs into a report; quote `verdict`, `exit_code`, `reason` and the
  `cache_key`-relevant `git` block when reporting.

## 7. Local integration files (git-ignored by the repository allowlist, created by `tools/tq.py install-local`)

`install-local` writes (idempotently, never overwriting edits without `--force`): `.claude/skills/test-queue/SKILL.md`,
`.claude/agents/test-queue.md` (a triage subagent that submits, waits, classifies a failure in at most 10 lines
and recommends the next step), and a marked `## Test queue` section in `AGENTS.md`, `GEMINI.md` and `CLAUDE.md`.
Templates live in `tools/tq_templates/` (tracked).

## 8. Out of scope

Distributed workers, a web UI, running arbitrary commands, hardware runs, pushing or merging.

## 9. Implementation notes (where reality differs from sections 1 to 8)

Code: `tools/tq.py` (thin CLI) and `tools/tq_*.py`; unit tests in `tools/tq_tests/` (host-only, fake runners,
temp `TQ_ROOT`); `python3 tools/check_tq.py` runs them plus a real-daemon smoke test and is part of
`check_switch_all.py`. Cache-key tool versions: `tools/tq_versions.json`.

- **Extra arguments and variables.** Every kind accepts `timeout`. `emulator` also accepts `keys` (alias,
  default `default`), `cache` (bool, section 4) and `log` (bool, keep the emulator output in the job log,
  default true). Env: `TQ_MAIN_CHECKOUT` (override main checkout discovery), `TQ_LIMIT_HEAVY`,
  `TQ_LIMIT_EMULATOR`, `TQ_LIMIT_LIGHT`, `TQ_LOG_MAX_BYTES`, `TQ_KEYS_DIR` (fallback for `keys.default`).
- **`build_runtime`**: `target` is `compile` (`--compile-only`) or `link` (`--link`) of
  `tools/build_switch_runtime.py`. That script exists on `main` since the M3 merge; on older branches the job is `not_run` with
  reason `script-missing`. The same reason applies to any missing tool script.
- **`build_generated`**: `sample` (script default), `all` (`--all`), `patched` (`--all --variant patched`);
  `patched` is `not_run` with reason `unsupported-mode` when the worktree's script has no `--variant`.
- **`emulator`**: `nro` is relative to the worktree (under `build/`, may be built by an earlier queued job and
  is checked when the job starts: `nro-missing`). `timeout` is the runner's marker timeout; the wall limit is
  `timeout + soak + 120` so the runner's own verdict (`emulator-timeout`, exit 3) normally fires before the
  worker's `timeout`. `sdmc` and `zip` aliases are validated and hashed into the cache key and passed
  (`--sdmc`, `--zip`, supported on `main` since M3); on older branches they are passed only when the worktree's `tools/run_switch_emulator.py` supports them, else `not_run` with
  `runner-lacks-sdmc` or `runner-lacks-zip`. No keys alias: `not_run` / `keys-not-configured`.
- **Containers** are named and removed by the underlying tool (`run_switch_emulator.py` names them
  `sims2-switch-emulator-<id>` and kills them in `finally`), not `tq-<id>`. To let that cleanup run, a timeout
  or cancel sends SIGINT to the process group, then SIGTERM after 10 s, then SIGKILL after 5 more seconds.
- **Verdict details.** A `check` whose output starts with `SKIPPED` is `not_run` / `skipped`. `check_all`
  exit 0 with skipped checks is `pass` with reason `pass-with-skipped` and `summary.skipped` listing them
  (skipped is not passed: read the list); `summary.matched=false` means the table parser did not recognise the
  output. Wait timeout prints `{"id","state","verdict":"not_run","reason":"wait-timeout"}`; `result` of an
  unfinished job gives reason `not-finished`. Errors print `{"error","type"}` and exit 2.
- **Cache.** `diff_sha256` covers `git diff HEAD` plus the contents of untracked, non-ignored files. Results
  with reason `timeout`, `worker-restarted` or `cancelled` are never cached, nor is `not_run`. The `timeout`
  argument is not part of the key.
- **Cancel.** A cancelled job has state `cancelled` and a result `not_run` / `cancelled`. Stopping the daemon
  (SIGTERM) cancels running jobs and waits up to 60 s. There is no `stop-daemon` command; send SIGTERM to the pid
  from `status`.
- **Log path** in results is `build/queue/logs/<id>.log` relative to the queue root's parent; with `TQ_ROOT` the
  files are under `$TQ_ROOT/logs/`. Log lines have the real paths of aliases replaced by `<keys:default>`,
  `<sdmc:name>`, `<zip:name>`.

## 10. Running under each CLI

### 10.1 Design rule

**The daemon runs outside agent sandboxes.** It starts Docker, which the Claude Code and Antigravity
sandboxes cannot reach (Codex: unverified), and it must outlive any single agent session. Agents are
clients: they only submit, wait and read through files under the **main checkout's** `build/queue`. An agent
sandbox therefore needs write access to exactly that directory and nothing else; the client commands
(`submit`, `wait`, `status`, `result`, `logs`, `cancel`, `watch`) write nowhere else (no `/tmp`, no
bytecode, no git index refresh).

The daemon is always started from the main checkout's `tools/tq.py`, never from a worktree that may be
deleted later (a daemon started from a removed Codex worktree stalled every job on 2026-12-04). The
owner starts it once with the systemd user unit (`python3 tools/tq.py install-service`) or
`nohup python3 tools/tq.py daemon &` from a normal terminal.
