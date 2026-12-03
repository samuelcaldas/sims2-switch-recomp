# Nintendo Switch port, M0 + M1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Scaffold the Switch homebrew target (toolchain, libnx, hello `.nro`, emulator spike) and introduce the platform macro layer and guest-memory abstraction, with Android output unchanged.

**Architecture:** A new `switch/` platform directory plus `tools/build_switch.py` build a `.nro` inside the `devkitpro/devkita64` Docker image. Existing `__ANDROID__` guards move behind `android/host/platform.h`; the mmap-based guest memory in `memory.c` moves behind `android/host/guest_mem.h` with a POSIX backend now and a libnx backend later (M2). New logic is tested on the host first.

**Tech Stack:** C11, Python 3 (stdlib only for new checks, same style as `tools/check_*.py`), Docker (`docker-dev` context), devkitA64/libnx, git submodules.

**Spec:** `docs/superpowers/specs/2026-12-03-nintendo-switch-port-design.md`

## Global Constraints
- Full-memory title-takeover is the only supported Switch launch mode; applet mode is out of scope.
- Reuse the ARM64 generated code and GLES renderer; no Switch fork of `android/host` or `android/render`.
- The Android and Linux desktop builds must not regress; Android preprocessed output per touched file stays identical.
- `VOID_GUEST_BASE = 0x2000000000`, 4 GiB span (`recomp_types.h`) is unchanged.
- Builds and emulator runs happen in Docker (`docker-dev` context); images pinned by digest.
- Firmware and `prod.keys` are user-supplied, mounted as secrets; never committed, logged, printed or baked into an image.
- Atomic commits (one logical change each), trailers on every commit:
  `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>` and
  `Claude-Session: https://claude.ai/code/session_01VbncqV1qe3BUep88uW6eCu`.
- New checks live in `tools/check_switch_*.py` (stdlib only) and C probes in `android/tools/`; each exits non-zero on failure.
- `CLAUDE.md` is git-ignored (private): edit it, do not commit it. Never `git add -f` it.
- Code style per user rules: fail fast, validate environment before heavy work, functions short, constants not magic numbers.

## Review Focus
- Docker missing, wrong context, or image digest unset: scripts abort with a clear message before any build (Tasks 1, 3, 4).
- `prod.keys`/firmware absent or unreadable: emulator runner exits 2 before launching; message never contains key contents or key file text (Task 4).
- Both or neither platform macro defined (e.g. `__ANDROID__` and `__SWITCH__`): compile error, not a silent default (Task 6).
- Re-running `build_switch.py` twice yields a byte-identical `.nro` (idempotent, deterministic) (Task 3).
- Guest-memory edge cases: zero size, unaligned size/address, commit outside the reservation, double decommit, double release: return `-1` with `errno`, no crash; page-pool exhaustion returns `-ENOMEM` (Tasks 8, 10).

---

### Task 1: Pinned Switch toolchain image

**Files:**
- Create: `docker/switch/Dockerfile`, `tools/switch_toolchain.py`, `tools/check_switch_toolchain.py`

**Interfaces:**
- Produces: `switch_toolchain.parse_packages(text: str) -> dict[str, str]` (name→version from `dkp-pacman -Q` lines), `switch_toolchain.missing_required(packages: dict[str, str]) -> list[str]` (required: `libnx`, `switch-mesa`, `devkitA64`), `switch_toolchain.require_docker(context: str) -> None` (raises `SystemExit` with message if `docker --context <context> info` fails), CLI `python3 tools/switch_toolchain.py --verify`.

- [ ] **Step 1: Write failing test** `tools/check_switch_toolchain.py`: `parse_packages("libnx 4.8.0-1\nswitch-mesa 24.0-1\n") == {"libnx":"4.8.0-1","switch-mesa":"24.0-1"}`; `missing_required({"libnx":"1"}) == ["devkitA64","switch-mesa"]`; `require_docker("no-such-context")` raises `SystemExit` whose message names the context; Dockerfile's `FROM` line contains `@sha256:` (digest pinned).
- [ ] **Step 2: Run** `python3 tools/check_switch_toolchain.py`. Expected: FAIL (module missing).
- [ ] **Step 3: Implement** `tools/switch_toolchain.py`; `--verify` runs `docker --context docker-dev run --rm <image> dkp-pacman -Q` and reports missing packages (clang is reported as optional). Write `docker/switch/Dockerfile` as `FROM devkitpro/devkita64@sha256:<digest>`; obtain the digest with `docker --context docker-dev pull devkitpro/devkita64:latest` and `docker inspect --format '{{index .RepoDigests 0}}'`; add a comment with the pull date.
- [ ] **Step 4: Run** the check, expect PASS; then `python3 tools/switch_toolchain.py --verify` and record in the commit message whether `switch-mesa` and `clang` are present. If `switch-mesa` is missing, add `RUN dkp-pacman -S --noconfirm switch-mesa` to the Dockerfile and re-verify.
- [ ] **Step 5: Commit** `git add docker/switch tools/switch_toolchain.py tools/check_switch_toolchain.py && git commit` ("Add pinned Switch toolchain image and verifier").

### Task 2: libnx submodule and dependency record

**Files:**
- Create: `tools/check_switch_dependencies.py`
- Modify: `.gitmodules`, `dependencies.json`, `THIRD_PARTY_NOTICES.md`, `reference/libnx` (submodule)

**Interfaces:**
- Produces: `dependencies.json` key `"libnx"` with `url`, `revision`, `directory: "reference/libnx"`, `license: "ISC"`, `submodule: true`.

- [ ] **Step 1: Write failing test**: loads `dependencies.json` and `.gitmodules`; asserts `libnx` entry has the five fields above, `.gitmodules` has `reference/libnx` with `https://github.com/switchbrew/libnx.git`, and `git -C reference/libnx rev-parse HEAD` equals `revision`.
- [ ] **Step 2: Run** it, expect FAIL (no entry).
- [ ] **Step 3: Implement**: `git submodule add https://github.com/switchbrew/libnx.git reference/libnx`; pin the current release tag's commit; add the `dependencies.json` entry (note: "headers and reference only; the linked libnx comes from the toolchain image"); add an ISC notice block to `THIRD_PARTY_NOTICES.md` by copying libnx's `LICENSE.md`.
- [ ] **Step 4: Run** the check, expect PASS.
- [ ] **Step 5: Commit** ("Add libnx submodule and dependency record").

### Task 3: Hello-world `.nro` build (deterministic)

**Files:**
- Create: `switch/src/main.c`, `switch/Makefile`, `tools/build_switch.py`, `tools/check_switch_nro.py`

**Interfaces:**
- Consumes: Task 1 `switch_toolchain.require_docker`.
- Produces: `python3 tools/build_switch.py [--output build/switch]` writing `build/switch/sims2.nro`; `switch/src/main.c` prints the exact line `SIMS2_SWITCH_BOOT_OK` through `consoleInit`/stdout and exits on `PLUS` or after the frame loop ends.

- [ ] **Step 1: Write failing test** `check_switch_nro.py`: runs `build_switch.py` twice into two output directories; asserts file exists, bytes at offset `0x10` equal `b"NRO0"`, and both builds have identical SHA-256 (determinism). Also asserts `build_switch.py --output x` with an unreachable Docker context (env `DOCKER_CONTEXT=none`) exits non-zero before creating `x`.
- [ ] **Step 2: Run** it, expect FAIL.
- [ ] **Step 3: Implement**: `build_switch.py` validates Docker (Task 1), then `docker --context docker-dev run --rm -v <repo>:/src -w /src/switch <image> make OUTPUT=...`; `switch/Makefile` follows the devkitPro `switch_rules` template, with `-ffile-prefix-map` and no timestamp inputs so output is reproducible. If the toolchain embeds a timestamp, strip it and document why in a comment.
- [ ] **Step 4: Run** the check, expect PASS (including identical hashes).
- [ ] **Step 5: Commit** ("Add hello-world Switch NRO build").

### Task 4: Emulator acceptance spike (go/no-go)

**Files:**
- Create: `docker/switch/emulator/Dockerfile`, `tools/run_switch_emulator.py`, `tools/check_switch_emulator.py`, `docs/adr/0001-switch-emulator-acceptance.md`

**Interfaces:**
- Consumes: Task 3 `build/switch/sims2.nro`.
- Produces: `python3 tools/run_switch_emulator.py --nro PATH --keys DIR --timeout SECONDS` → exit 0 when stdout/log contains `SIMS2_SWITCH_BOOT_OK`, exit 2 on invalid input (missing/unreadable `DIR/prod.keys`, missing NRO, timeout ≤ 0), exit 3 on timeout, exit 4 when the emulator ran but the marker is absent. Function `validate_inputs(nro: Path, keys: Path, timeout: int) -> None` raising `ValueError`.

- [ ] **Step 1: Write failing test** `check_switch_emulator.py` (no emulator needed): `validate_inputs` raises `ValueError` for a missing keys dir, empty dir, missing `prod.keys`, missing NRO, `timeout=0`; the message for a bad keys dir does not contain the file's contents (create a temp `prod.keys` containing `SECRETMARKER`, make it unreadable, assert `SECRETMARKER` not in message); CLI exits 2 for each case.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** the runner (validate first, then `docker run` of the emulator image with keys mounted read-only, `--network none`, wall-clock timeout, software rendering env). Start with Eden per the spec's recon; time-box the spike to find a way to launch the `.nro` and get the marker out (stdout, log file or screenshot OCR). Write `docs/adr/0001-...md` with: what was tried, result, and decision: either "emulator acceptance feasible" (document command) or "no-go: CI gates on build + NRO validation only; emulator run is local". Record unverified items honestly.
- [ ] **Step 4: Run** the check, expect PASS. If a user-supplied keys dir exists locally, also run the full runner once and record the exit code in the ADR; otherwise state that it was not run.
- [ ] **Step 5: Commit** ("Add Switch emulator runner and acceptance ADR").

### Task 5: Platform macro header

**Files:**
- Create: `android/host/platform.h`, `android/tools/platform_header_check.c`, `tools/check_platform_header.py`
- Modify: `android/host/host.h` (include `platform.h` before other project includes)

**Interfaces:**
- Produces: macros `VOID_PLATFORM_IS_ANDROID`, `VOID_PLATFORM_IS_SWITCH`, `VOID_PLATFORM_IS_DESKTOP` (each 0 or 1, exactly one is 1) and `VOID_PLATFORM_NAME` (`"android"|"switch"|"desktop"`). Detection: `__SWITCH__`, `__ANDROID__`, `VOID_DESKTOP_TEST`.

- [ ] **Step 1: Write failing test** `check_platform_header.py` compiling `platform_header_check.c` with host `cc` under: `-D__ANDROID__` → android; `-D__SWITCH__` → switch; `-DVOID_DESKTOP_TEST` → desktop (each prints `VOID_PLATFORM_NAME`); `-D__ANDROID__ -D__SWITCH__` → compile fails with `#error` text containing `multiple platforms`; no defines → compile fails with text containing `no platform`.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** `platform.h` with `#error` guards; include it from `host.h`.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** ("Add platform detection header").

### Task 6: Move `__ANDROID__` guards behind `platform.h`

**Files:**
- Modify (one commit per file, in this order): `android/host/core.c`, `sims2_cheats.c`, `sims2_touch.c`, `sims2_settings.c`, `sims2_normalmap.c`, `sims2_shaderasm.c`, `d3d9_shader.c`
- Create: `tools/check_platform_guards.py`

**Interfaces:**
- Consumes: Task 5 macros. Produces: no raw `__ANDROID__` in these files; each `#ifdef __ANDROID__` becomes `#if VOID_PLATFORM_IS_ANDROID`. Where a block is really "not desktop" (e.g. `d3d9_shader.c` GLSL profile choice), read the block first and use `!VOID_PLATFORM_IS_DESKTOP` only if the Switch must take that path too; note each such decision in the commit message.

- [ ] **Step 1: Write failing test** `check_platform_guards.py`: scans `android/host/*.c` for `__ANDROID__` outside `platform.h`, `android_main.c`, `audio.c`, `perf_hint.c`; fails listing offenders. For every touched file also checks that `cc -E -D__ANDROID__ -Itools/desktop/include -Iandroid/runtime -Iandroid/host` output (line markers removed) equals a baseline saved at `tools/baselines/platform_guards/<file>.i` generated from `HEAD~` before the edit (Step 3 generates baseline first).
- [ ] **Step 2: Run**, expect FAIL (offenders listed).
- [ ] **Step 3: For each file**: generate baseline, edit, run the check; if a file cannot preprocess on Linux without the NDK, document that and skip its identity check explicitly in the script output.
- [ ] **Step 4: Run** the check, expect PASS; run `python3 tools/build_desktop.py --jobs 4` if generated sources are present and report the result, otherwise state it was not run.
- [ ] **Step 5: Commit per file** ("Use platform.h in <file>").

### Task 7: Guest memory interface and POSIX backend

**Files:**
- Create: `android/host/guest_mem.h`, `android/host/guest_mem_posix.c`, `android/tools/guest_mem_check.c`, `tools/check_guest_mem.py`

**Interfaces:**
- Produces (all return `0` on success, `-1` with `errno` on failure unless noted):
  `typedef enum { GUEST_MEM_NONE, GUEST_MEM_R, GUEST_MEM_RW, GUEST_MEM_RX, GUEST_MEM_RWX } guest_mem_prot;`
  `void *guest_mem_reserve(void *want, size_t span);` (NULL + `errno` on failure; PROT_NONE, no-reserve; `want` NULL means any)
  `int guest_mem_commit(void *addr, size_t size, guest_mem_prot prot);`
  `int guest_mem_decommit(void *addr, size_t size);` (contents become zero on next commit)
  `int guest_mem_release(void *addr, size_t size);`
  `int guest_mem_map_file(void *addr, size_t size, int fd, uint64_t offset, guest_mem_prot prot, int shared);`
  `size_t guest_mem_page_size(void);`

- [ ] **Step 1: Write failing test** `guest_mem_check.c` + `check_guest_mem.py` (compile with host `cc`, run): reserve 4 GiB; commit 1 page RW, write `0xAB`, read back; decommit then recommit reads `0`; `commit(size=0)`, unaligned address, and address outside the reservation each return `-1` (`EINVAL`); double decommit and double release do not crash; `map_file` of a temp file maps its bytes at `addr`.
- [ ] **Step 2: Run**, expect FAIL (no implementation).
- [ ] **Step 3: Implement** with `mmap`/`mprotect`/`madvise(MADV_DONTNEED)`/`munmap`; validate alignment and range against the reservation at function start (fail fast).
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** ("Add guest memory interface with POSIX backend").

### Task 8: Route `memory.c` through `guest_mem`

**Files:**
- Modify: `android/host/memory.c` (call sites around lines ~118-121, 189-197, 299-333, 459-461, 509-517, 539, 612-624, 850), `tools/build_android.py` (add `guest_mem_posix.c` to `host_sources()`), `tools/build_desktop.py` inherits via `B.host_sources()`
- Test: `android/tools/heap_check.c` (existing), `tools/check_guest_mem_routing.py`

**Interfaces:**
- Consumes: Task 7. Produces: `memory.c` has no direct `mmap`/`munmap`/`mprotect`/`madvise` calls on guest ranges; host-file maps (`unpack.c`, `zipmount.c`, texcache) are untouched. The ARM32 segmented path (`VOID_GUEST_SEGMENTED`, `MAP_FIXED_NOREPLACE`) stays in the POSIX backend behind an extra parameter or a segmented-only function if the interface cannot express it; keep the signature from Task 7 for the 64-bit path.

- [ ] **Step 1: Write failing test** `check_guest_mem_routing.py`: greps `memory.c` for `\b(mmap|munmap|mprotect|madvise)\(` and fails on any hit; then builds and runs the existing `android/tools/heap_check.c` per its documented invocation and requires exit 0.
- [ ] **Step 2: Run**, expect FAIL (grep hits). Record the `heap_check` baseline result first.
- [ ] **Step 3: Implement** the routing one logical group at a time (reserve, commit/decommit, release, file map, heap page release), re-running `heap_check` after each group.
- [ ] **Step 4: Run** the check and `python3 tools/check_guest_mem.py`, expect PASS; run `python3 tools/build_desktop.py --jobs 4` if generated sources exist and report.
- [ ] **Step 5: Commit** one commit per group ("Route guest <group> through guest_mem").

### Task 9: Page-pool model for the Switch backend

**Files:**
- Create: `switch/platform/page_pool.h`, `switch/platform/page_pool.c`, `android/tools/page_pool_check.c`, `tools/check_page_pool.py`

**Interfaces:**
- Produces: `typedef struct page_pool page_pool;` `page_pool *page_pool_create(size_t page_size, size_t page_count);` (NULL on `page_size == 0`, non-power-of-two, or `page_count == 0`) `int page_pool_map(page_pool *pool, uint64_t virtual_page, size_t count);` (0; `-ENOMEM` when exhausted, `-EEXIST` if any page already mapped, `-EINVAL` for `count == 0`) `int page_pool_unmap(page_pool *pool, uint64_t virtual_page, size_t count);` (0; `-ENOENT` if any page not mapped) `size_t page_pool_free_count(const page_pool *pool);` `void page_pool_destroy(page_pool *pool);` Pure C, no libnx: this is the portable bookkeeping the M2 libnx backend (`svcMapMemory` into the reserved window) will drive.

- [ ] **Step 1: Write failing test**: pool of 4 pages: map 3 → free 1; map 2 more → `-ENOMEM` and free count unchanged (no partial mapping); map same page twice → `-EEXIST`; unmap unmapped → `-ENOENT`; unmap then remap succeeds; create with page_size 0 / 3 / count 0 → NULL; 0/1/many page counts; `destroy(NULL)` is safe.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Implement** with a bitmap of virtual-to-backing assignment; operations are all-or-nothing.
- [ ] **Step 4: Run**, expect PASS.
- [ ] **Step 5: Commit** ("Add portable page pool model for Switch guest memory").

### Task 10: Docs, `CLAUDE.md`, and aggregate check

**Files:**
- Create: `docs/README.md`, `docs/sot/switch.md`, `tools/check_switch_all.py`, `tools/check_switch_docs.py`
- Modify: `README.md` (Switch section: status "M0/M1 scaffolding, not playable", build command, no game data/keys), `CLAUDE.md` (local only, not committed), `docs/adr/` index entry

**Interfaces:**
- Consumes: all checks above. Produces: `python3 tools/check_switch_all.py` running every `tools/check_switch_*.py`, `check_platform_*.py`, `check_guest_mem*.py`, `check_page_pool.py`; exit non-zero if any fail or if Docker-dependent ones are skipped without being reported.

- [ ] **Step 1: Write failing test** `check_switch_docs.py`: `README.md` contains `Nintendo Switch` and `tools/build_switch.py`; `docs/README.md` links to `docs/sot/switch.md` and the spec and the ADR (all links resolve to existing files); `docs/sot/switch.md` mentions `VOID_GUEST_BASE`, `guest_mem`, `page_pool`, title-takeover.
- [ ] **Step 2: Run**, expect FAIL.
- [ ] **Step 3: Write** the docs; `CLAUDE.md`: replace "Boilerplate" with project rules (target platforms, build/test commands via `check_switch_all.py`, Docker context `docker-dev`, spec-driven + TDD + atomic-commit workflow, keys never committed, allowlist `.gitignore` caveat, link to spec and plan). Implement `check_switch_all.py`.
- [ ] **Step 4: Run** `python3 tools/check_switch_docs.py` then `python3 tools/check_switch_all.py`, expect PASS (Docker-dependent checks reported explicitly if Docker is unavailable).
- [ ] **Step 5: Commit** docs and tools (not `CLAUDE.md`): "Document Switch target and add aggregate check".

---

## Self-Review
- Spec coverage: M0 (Tasks 1-4, docs in 10), M0b emulator spike (4), M1 macro layer (5-6), memory abstraction (7-9), allowlist done earlier, `CLAUDE.md` (10). M2-M5 intentionally excluded per spec.
- Types: `guest_mem_*` names and `page_pool_*` names are consistent between Tasks 7-9; `VOID_PLATFORM_IS_*` consistent across 5-6.
- Open items flagged inside tasks instead of assumed: `switch-mesa`/`clang` presence (Task 1), emulator feasibility (Task 4), non-NDK preprocessing (Task 6).
