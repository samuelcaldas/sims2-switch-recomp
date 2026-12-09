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
| `ensure-daemon` | Start the worker in the background if it is not running (idempotent), always from the **main checkout's** `tools/tq.py`. If a stale daemon is running and the queue is idle, it restarts it (`"restarted"`). Prints `{"daemon":"started"|"restarted"|"running","pid":N,"source":PATH}` (plus `"stale":true` and a stderr warning when a stale daemon could not be restarted because jobs are running or queued). Inside a sandbox that blocks starting a process, or when the worker is unreachable, it exits 2 telling you to start it outside the sandbox (section 10). | 0, 2 on failure |
| `daemon` | Run the worker in the foreground (for systemd or `nohup`). | 0 on clean stop |
| `submit KIND [--worktree PATH] [--arg KEY=VALUE ...] [--priority N] [--no-cache] [--wait SECONDS]` | Validate and enqueue a job; prints `{"id":...,"state":"queued"|"done","cached":bool}`. With `--wait` it blocks like `wait`. | 0 accepted, 2 invalid input |
| `wait ID [--timeout SECONDS]` | Block until the job ends; prints the result document. | 0 verdict `pass`, 1 `fail`, 3 `not_run` or wait timeout, 2 unknown id |
| `status [ID]` | One job, or the queue summary (running, queued, counts, daemon pid, `daemon_source` = path of the running code, `daemon_stale` = that path is gone, is not the main checkout's `tools/tq.py`, or any `tools/tq*.py` is newer than `daemon.pid`, load). | 0 |
| `status --line` | One plain-text line for a statusLine or hook: `tq: daemon up \| running N \| queued N \| load X` (`daemon down` or `daemon stale` instead of `up`). The only other non-JSON output besides `logs`. | 0 |
| `watch [ID ...] [--interval 10] [--max-seconds N] [--daemon-alert\|--no-daemon-alert]` | Streaming monitor: one flushed stdout line per transition, `<kind> <id> <state> verdict=<v> reason=<r>` (`-` when unknown). History is not replayed; a named job is printed once at start so a finished job is never silent. `DAEMON DOWN` / `DAEMON STALE` once per condition (re-armed when it clears). With IDs it exits when all ended: 0 all pass, 1 any fail (wins), 3 any not_run or still open at `--max-seconds`; unknown id 2. Without IDs it runs until `--max-seconds` (default unbounded) and exits 0. | 0, 1, 3, 2 |
| `list [--state S] [--limit N]` | Recent jobs, newest first. | 0 |
| `result ID` | The stored result document. | as `wait` |
| `logs ID [--tail N]` | Last N lines of the raw log (default 80). The only command that prints non-JSON. | 0 |
| `cancel ID` | Cancel a queued job, or terminate a running one (process group). | 0 |
| `prune [--days N]` | Delete old logs and results (default 14 days). | 0 |
| `install-local [--cli claude\|codex\|agy\|all] [--force]` | Write the per-CLI integration files (section 7). JSON report per file. | 0, 2 |
| `install-service [--write] [--force]` | Print (default) or write `~/.config/systemd/user/sims2-tq.service` (never over an edited file without `--force`, never runs `systemctl`) and print the owner commands. | 0 |
| `print-config --cli claude\|codex\|agy` | Print, never write, the settings the owner must add, each labelled OFFICIAL or UNVERIFIED with a doc URL. | 0, 2 |

`wait` poll hint: a foreground shell command is cut after 1 to 2 minutes in most CLIs, so agents call
`wait ID --timeout 100` in a loop while it exits 3 with reason `wait-timeout` (no code change; the default
without `--timeout` blocks until the job ends).

Job ids are `YYYYMMDD-HHMMSS-<6 hex>`. `--arg` values never contain shell syntax; the worker passes them as
argv elements.

## 2. Job kinds (allowlist; anything else is rejected with exit 2)

| Kind | Args | Resource class | Summary fields in the result |
|---|---|---|---|
| `check` | `script` (a file name matching `tools/check_*.py`) | light | exit code, last 10 lines on fail |
| `check_all` | `require_all` (bool), `group` (`all`/`fast`/`slow`, default `all`) | light | per-check table `[{name,status,detail}]`, counts, red list |
| `build_nro` | `source`, `target`, `output` (under `build/`) | heavy | NRO path, size, sha256, build seconds |
| `build_generated` | `mode` (`sample`/`all`/`patched`), `jobs` | heavy | object counts, cache hits, seconds, undefined symbols |
| `build_runtime` | `target` | heavy | compile summary or linked NRO, depending on target |
| `emulator` | `nro`, `marker`, `timeout`, `soak`, `hold_after_marker`, `require_zip`, `sdmc` (alias), `zip` (alias), `log` | emulator | runner exit code, marker found, milestone digest (section 4), heartbeat count, checksum lines |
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

- **Claude Code**, **Codex** and **Antigravity (agy)** share the CLI; per-CLI skills, subagents and rules
  are installed by `install-local --cli` (section 7); the operating details are in section 10.
- Rules for every agent: submit, `wait ID --timeout 100` in a loop (or `watch ID`), read the JSON `summary`
  first and the log tail only if the verdict is `fail` or `not_run`; never paste raw logs into a report;
  quote `verdict`, `exit_code`, `reason` and the `git` block when reporting.

## 7. Local integration files (git-ignored by the repository allowlist, created by `tools/tq.py install-local`)

`install-local [--cli claude|codex|agy|all] [--force]` (default `all`) writes idempotently, never overwriting
an edited file without `--force` (status per file: created, updated, unchanged, kept-edited). Templates live
flat in `tools/tq_templates/` (tracked; `.gitignore` allows `*.md`, `*.toml`, `*.yaml` there).

| CLI | Files |
|---|---|
| Claude Code | `.claude/skills/test-queue/SKILL.md`, `.claude/agents/test-queue.md` (haiku, Bash+Read, `maxTurns`, foreground triage), managed block in `CLAUDE.md` |
| Codex | `.agents/skills/test-queue/SKILL.md` (shared with agy), `.agents/skills/test-queue/agents/openai.yaml` (`allow_implicit_invocation: true`), `.codex/agents/test-queue.toml`, managed block in `AGENTS.md` |
| agy | `.agents/skills/test-queue/SKILL.md` (shared), `.agents/agents/test-queue.md`, managed block in `AGENTS.md`, 3-line pointer block in `GEMINI.md` |

The managed block (`BEGIN`/`END` markers, about 20 lines) keeps its position on re-run; when absent it is
appended to `AGENTS.md` and inserted at the top of `CLAUDE.md`. `GEMINI.md` only points to `AGENTS.md`
because agy reads both files (cumulatively), so the text is not loaded twice.

**Worktrees.** These files are git-ignored, so each worktree needs its own copy. Codex scans `.agents/skills`
and `AGENTS.md` from the working directory up to the repository root, and agy stops at the repository root
too; for a session in `.worktrees/<name>` that root is the worktree, so the main checkout's ignored files are
not inherited. Run `install-local --cli codex|agy` in every worktree where those agents run (user-level skill
directories are the alternative). Whether Claude Code reads a parent directory's `CLAUDE.md` or skills from a
worktree is UNVERIFIED (not in the docs read); run `install-local --cli claude` there as well.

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
- **Emulator job log holds the run twice.** With `log=true` the job log has, in this order: the emulator stream from the first
  heartbeat on, an `=== SDMC ls BEGIN ===` / `=== SDMC sims2-log.txt BEGIN ===` dump (at most the first 200 lines of the app's
  `sims2-log.txt`), then `marker found` / `--- emulator output ---` with the complete output from process start (only this
  part has the start-up lines `SIMS2_SWITCH_BUILD`, `_MEM`, `_INI`, `_ZIP`, `_BOOT_OK`), and the dump again. Count a pattern
  in one part (observed: 253 008 `InvalidCurrentMemory` in the first part, 253 010 in the second), never with `grep -c` over
  the whole file, which doubles it.
- **`build_runtime`**: `target=compile` runs `--compile-only --require-clean`, expects no NRO, and
  reports the source sweep's file/pass/fail counts. The parser also rejects a summary with failed
  sources if the script exits zero. `target=link` runs `--link` and requires the resulting
  `sims2_m3.nro`, reported with size and SHA-256. The script exists on `main` since the M3 merge;
  on older branches the job is `not_run` with reason `script-missing`.
- **`build_generated`**: `sample` (script default), `all` (`--all`), `patched` (`--all --variant patched`);
  `patched` is `not_run` with reason `unsupported-mode` when the worktree's script has no `--variant`.
- **`emulator`**: `nro` is relative to the worktree (under `build/`, may be built by an earlier queued job and
  is checked when the job starts: `nro-missing`). `timeout` is the runner's marker timeout; the wall limit is
  `timeout + hold_after_marker + soak + 120` so the runner's own verdict (`emulator-timeout`, exit 3) normally fires before the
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

### 10.2 Per-CLI install paths and limits that matter

| | Claude Code | Codex CLI | Antigravity CLI (agy) |
|---|---|---|---|
| Skill | `.claude/skills/test-queue/SKILL.md` | `.agents/skills/test-queue/SKILL.md` | same shared file |
| Subagent | `.claude/agents/test-queue.md` | `.codex/agents/test-queue.toml` | `.agents/agents/test-queue.md` |
| Rules | `CLAUDE.md` block | `AGENTS.md` block | `AGENTS.md` block, `GEMINI.md` pointer |
| Skill limits | description + `when_to_use` cut at 1,536 chars; keep `SKILL.md` < 500 lines | frontmatter `name`, `description` only; skill list budget 2% of context | description <= 1,024 and name <= 64 chars recommended; body read limit 800 lines / 46,080 bytes |
| Rules limits | keep `CLAUDE.md` < 200 lines | `project_doc_max_bytes` 32 KiB | 24,000 bytes per rule file, 20,000-token budget |
| Foreground shell | 2 min default (max 10); a longer command moves to the background | `background_terminal_max_timeout` poll window 300000 ms | unverified |
| Sandbox | off by default; no `docker`; writable: working directory only | `codex exec` defaults to read-only; `workspace-write` plus `writable_roots` | namespace sandbox, no network, project folder read-write; Docker needs a rule outside it |

### 10.3 Wait and watch idioms

- **Claude Code.** Submit, then arm the `Monitor` tool with command
  `python3 tools/tq.py watch --max-seconds 1700` (or `watch ID`); each stdout line arrives as a
  notification; re-arm when it expires (Monitor's own limit is about 30 minutes). Alternatives: Bash with
  `run_in_background: true` and `wait ID --timeout 100`, or foreground `wait ID --timeout 100` in a loop;
  or the `test-queue` subagent, which returns a triage. `status --line` suits a `statusLine` command.
- **Codex.** Run `python3 tools/tq.py watch ID` in a shell if the session allows a background terminal,
  else loop `wait ID --timeout 100`. The `test-queue` subagent loops the same way.
- **agy.** Run `watch ID` in a shell task and list it with `/tasks`; subagents run in the background and
  show in `/agents`. In headless `agy -p`, unapproved commands are soft-denied (exit 0 with a stderr
  notice): add the allow rule from `print-config --cli agy` or pass `--dangerously-skip-permissions`.
- **Human.** `watch --max-seconds 3600` in a terminal, or `status --line` in a prompt.

If the worker is down or stale (`status --line`), agents ask the owner to start it; they do not rely on
`ensure-daemon` inside a sandbox, where a daemon may come up without Docker (jobs end `not_run` /
`docker-unreachable`).

### 10.4 Owner set-up (once)

1. `python3 tools/tq.py install-service --write`, then run the printed
   `systemctl --user daemon-reload && systemctl --user enable --now sims2-tq`. Stop any `nohup` daemon
   first (a second worker makes the unit restart in a loop).
2. `python3 tools/tq.py print-config --cli claude|codex|agy` and add the settings it prints by hand.
3. `python3 tools/tq.py install-local` in the main checkout and in each worktree where agents run (section 7).
   Files that exist from an older template are reported `kept-edited`: diff them against the template, then
   rerun with `--force` (the previous Claude skill and subagent are byte-identical to the old templates).
4. After merging a new `tq.py` (or `tq*.py`), `daemon_stale` becomes `true` (because `tools/tq*.py` is newer than `daemon.pid`). `ensure-daemon` restarts an idle stale daemon automatically; if jobs are running or queued, restart it manually once idle (`systemctl --user restart sims2-tq`).
5. Host packages for the ARM32 step of `tools/check_guest_mem_routing.py` (run by `check_android_verify.py` and
   `check_prepare_worktree.py`, so by `check_all`): `cpp-15-arm-linux-gnueabi`, `binutils-arm-linux-gnueabi`,
   `libgcc-15-dev-armel-cross`, `libc6-dev-armel-cross`, `linux-libc-dev-armel-cross` and `qemu-user`. Mark them
   manual once (`sudo apt-mark manual <packages>`): auto-installed packages are removed by `apt autoremove` and by
   the Software Updater. On 2026-12-09 an update removed the three `-dev-armel-cross` ones and both checks failed
   with `'_Float128' is not supported on this target` until they were reinstalled. If only the tools disappear, the
   step is skipped and `check_all` still shows PASS, with the SKIPPED note in the row detail (the header of the
   script lists what each package ships).

`status` reports `daemon_stale: true` when the running code was started from a path that no longer exists, is not the main checkout's `tools/tq.py`, or any `tools/tq*.py` has an `mtime` newer than `daemon.pid` (SIGTERM cancels running jobs).

### 10.5 Facts and their provenance

Fetched 2026-12-04. OFFICIAL means stated in the vendor documentation at the URL; UNVERIFIED means not found
or never tried.

| Fact | Label | Source |
|---|---|---|
| Claude skills live in `.claude/skills/<name>/SKILL.md`; `allowed-tools` pre-approves for the turn; unknown fields ignored | OFFICIAL | https://code.claude.com/docs/en/skills.md |
| Claude subagent fields (`tools`, `model`, `maxTurns`, `background`) | OFFICIAL | https://code.claude.com/docs/en/sub-agents.md |
| `Bash(python3 tools/tq.py:*)` is a valid rule; deny > ask > allow | OFFICIAL | https://code.claude.com/docs/en/permissions.md |
| Claude sandbox off by default, `docker` incompatible, writable: working directory | OFFICIAL | https://code.claude.com/docs/en/sandboxing.md |
| Foreground Bash 2 min default, 10 max, then backgrounded | OFFICIAL | https://code.claude.com/docs/en/tools-reference.md |
| Monitor streams each stdout line as a notification | OFFICIAL | https://code.claude.com/docs/en/tools-reference.md |
| Monitor's own timeout and limits | UNVERIFIED in docs (tool text: 30 min, re-arm) | tool description |
| Codex skills in `.agents/skills`, frontmatter `name` and `description`, `agents/openai.yaml` policy | OFFICIAL | https://learn.chatgpt.com/docs/ |
| Codex `sandbox_workspace_write.writable_roots`; `codex exec` default read-only; `project_doc_max_bytes` 32 KiB | OFFICIAL | https://learn.chatgpt.com/docs/ |
| Codex custom subagents in `.codex/agents/*.toml` (`name`, `description`, `developer_instructions`) | OFFICIAL | https://learn.chatgpt.com/docs/ |
| `interface.display_name` and `short_description` key names in `openai.yaml` | UNVERIFIED | (not in the facts read) |
| Docker socket access and daemon survival after a command exits, in the Codex sandbox | UNVERIFIED | not found |
| agy skills in `.agents/skills`, reads AGENTS.md and GEMINI.md, rule and skill size limits | OFFICIAL | https://antigravity.google/docs/skills and /rules |
| agy subagents in `.agents/agents/*.md` (`tools`, `model`, `commandExecutionPolicy`) | OFFICIAL | https://antigravity.google/docs/subagents |
| agy `permissions.allow` entry `command(...)`; headless soft-deny; sandbox has no network | OFFICIAL | https://antigravity.google/docs/sandbox and /cli/headless |
| agy settings file path, hook schema, interactive command timeout, background survival, `write_file(...)` rule syntax, subagent `tools` list syntax | UNVERIFIED | not found |

Nothing was tried inside the real Codex or agy sandboxes: the templates and `print-config` text are checked
by host tests only.

## Seeding a New Worktree (`tools/prepare_worktree.py`)

To avoid rebuilding the 446 generated objects (~15 min) in a fresh worktree, seed
the object caches (`build/switch/gen`, `gen-patched`, `patched`, `native-generated`)
from the main checkout as independent copies (reflink when the filesystem supports it, never hardlinks) without overwriting existing targets:

```sh
python3 tools/prepare_worktree.py --main-root /path/to/main --worktree .
```

## Cache Policy

Only `pass` verdicts are stored in the result cache (`tq_execute.is_cacheable`);
`fail` (including `build-error`) and `not_run` results are never cached so
environment fixes take effect immediately without `--no-cache`.

ZIP preflight: `[game] data=zip` in the effective `sims2.ini` requires a readable ZIP alias; tone and CodeMemory debug probes are exempt. `require_zip=1` explicitly requires a ZIP. Missing ZIP returns `not_run`, `reason=zip-missing`, before emulator launch; a run that did not start is not a pass. The runner has the equivalent `--require-game-zip` override.
