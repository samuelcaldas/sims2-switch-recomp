# Determinism and Test Queue Guarantees (SoT)

## 1. Test Queue (`tools/tq*.py`)

- **Cache policy (`tq_execute.is_cacheable`):** Only `pass` verdicts are cached;
  `fail` (including `build-error`) and `not_run` are never cached.
- **Stale-output guard (`start_ts`):** Build jobs verify output artifacts were
  written after `start_ts` so a no-op or skipped link cannot produce a false `pass`.
- **Daemon staleness & auto-restart:** The daemon tracks loaded `tq_*.py` module
  hashes (`daemon_stale`) and auto-restarts only when the queue is idle.

## 2. Build ID Determinism (`tools/build_switch_runtime.py`)

- `SIMS2_BUILD_UTC` uses `SOURCE_DATE_EPOCH` / commit timestamp when available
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
