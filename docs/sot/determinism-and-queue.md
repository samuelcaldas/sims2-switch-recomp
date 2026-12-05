# Determinism and Test Queue Guarantees (SoT)

## 1. Test Queue (`tools/tq*.py`)

- **Cache policy (`tq_execute.is_cacheable`):** Only `pass` verdicts are cached;
  `fail` (including `build-error`) and `not_run` are never cached.
- **Stale-output guard (`start_ts`):** Build jobs verify output artifacts were
  written after `start_ts` so a no-op or skipped link cannot produce a false `pass`.
- **Daemon staleness & auto-restart:** `daemon_stale` is true when `tools/tq.py` or
  any `tools/tq*.py` has an mtime newer than the daemon pid file (mtimes, not hashes).
  `ensure-daemon` restarts a stale daemon only when no job is running or queued;
  with a busy queue it only prints a warning.
- **Scope of the artifact guard:** `build_nro`, `build_generated` and `build_runtime`
  (via the parsers in `tools/tq_parsers.py`); `link()` also deletes the previous NRO
  and requires `exit 0` from the link command.

## 2. Build ID Determinism (`tools/build_switch_runtime.py`)

- The `-DSIMS2_BUILD_UTC` define uses `SOURCE_DATE_EPOCH` / commit timestamp when available
  so NRO builds from the same clean commit are reproducible.

## 3. Determinism Lint & Allowlist Ratchet

- `tools/check_determinism.py` scans `tools/*.py` for `datetime.now`, `time.time`,
  `random`, `uuid`, `os.environ`, and `non_atomic_write` (`build/` writes without
  `os.replace`).
- `tools/determinism_allowlist.json` is a shrinking ratchet: any stale rule or
  file entry with 0 matches fails `check_determinism.py` (tested in
  `tools/check_switch_determinism.py`).

## 4. Testing Lesson (Real Objects Over Mocks)

- Mocks that stub out `link()` / `run_link()` / `docker` can mask broken service
  names or missing bodies. Integration checks (`check_switch_m2_link.py`,
  `check_switch_m3_link.py`, `tq` `build_runtime`) must exercise real objects
  and verify output artifact `mtime` and `sha256`.
