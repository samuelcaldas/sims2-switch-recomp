# Nintendo Switch port: source of truth

Status: **M0/M1 scaffolding, NOT playable.** The Switch NRO only prints a boot marker.
Nothing here claims gameplay, performance or compatibility. Design intent lives in the
[design spec](../superpowers/specs/2026-12-03-nintendo-switch-port-design.md) and the
[launcher spec](../superpowers/specs/2026-12-03-switch-launcher-design.md); the delivered scope is
in the [M0/M1 plan](../superpowers/plans/2026-12-03-nintendo-switch-m0-m1.md).

## Architecture summary
- **Platform macros** (`android/host/platform.h`): exactly one of `__ANDROID__`, `__SWITCH__`,
  `VOID_DESKTOP_TEST` must be defined (none or several is a compile error). It exposes
  `VOID_PLATFORM_IS_ANDROID`, `VOID_PLATFORM_IS_SWITCH`, `VOID_PLATFORM_IS_DESKTOP`; `host.h`
  includes it first and Android-only guards in the host sources use these macros.
- **Guest address space**: guest 32-bit addresses map into a 4 GiB window at
  `VOID_GUEST_BASE` = `0x2000000000` (`ADDR(va) = (uint32_t)va + VOID_GUEST_BASE`).
- **guest_mem** (`android/host/guest_mem.h`, POSIX implementation `guest_mem_posix.c`):
  `guest_mem_reserve/commit/decommit/release/map_file/page_size`; `memory.c` routes its raw
  `mmap`/`munmap`/`mprotect`/`madvise` calls through it on the 64-bit non-segmented path.
  Known gaps: no partial release (sub-range frees must decommit; release only for teardown);
  no per-page protection query (`memory.c` keeps its own page state); host pages larger than
  the 4 KiB guest page are not expressed; decommit zeroing holds at host-page granularity;
  the segmented ARM32 path is not covered (reserve rejects span 0); no Switch backend yet.
- **page_pool** (`switch/platform/page_pool.[ch]`): portable model of how Switch guest memory
  will be backed, mapping virtual pages inside the window to a bounded pool of backing pages
  (sorted array plus free-index stack, O(log n) range validation, all-or-nothing map/unmap,
  not thread-safe). It is host-testable and not yet wired to libnx.
- **Memory mode**: title-takeover (full memory) only; applet mode is out of scope.
- **Toolchain**: pinned devkitPro image `docker/switch/Dockerfile` (libnx 4.12.0, devkitA64),
  `tools/switch_toolchain.py`, libnx submodule `reference/libnx` at v4.12.0. Docker context
  `docker-dev` (override with `SIMS2_DOCKER_CONTEXT`).
- **Emulator**: `docker/switch/emulator/` runs a third-party Ryujinx 1.3.31 build under Xvfb
  with `--network none`, non-root, keys mounted read-only. Decision and security notes:
  [ADR 0001](../adr/0001-switch-emulator-acceptance.md).

## Commands
| Purpose | Command |
| --- | --- |
| Build NRO | `python3 tools/build_switch.py` |
| Emulator run | `python3 tools/run_switch_emulator.py --nro build/switch/sims2.nro --keys <DIR> --timeout 120` |
| Everything | `python3 tools/check_switch_all.py [--require-all]` |
| Toolchain image | `python3 tools/check_switch_toolchain.py` |
| libnx pin | `python3 tools/check_switch_dependencies.py` |
| NRO build and determinism (Docker) | `python3 tools/check_switch_nro.py` |
| Emulator runner input validation | `python3 tools/check_switch_emulator.py` |
| Platform header / guards | `python3 tools/check_platform_header.py`, `python3 tools/check_platform_guards.py` |
| guest_mem and routing | `python3 tools/check_guest_mem.py`, `python3 tools/check_guest_mem_routing.py` |
| page_pool | `python3 tools/check_page_pool.py` |
| These docs | `python3 tools/check_switch_docs.py` |

`check_switch_all.py` reports Docker-dependent checks as SKIPPED (with the reason) when the
Docker context is unusable; `--require-all` turns any skip into a failure. Any "SKIPPED" text a
check prints is surfaced in the table. The aggregate runs `check_platform_guards.py --base
<git merge-base HEAD main>`, so on plain Linux its row reads `PASS (7 identity checks SKIPPED,
not verified)` (the count is the number of Task 6 migrated host files changed since the base:
core.c, sims2_cheats.c, sims2_touch.c, sims2_settings.c, sims2_normalmap.c, sims2_shaderasm.c,
d3d9_shader.c; memory.c changes on purpose for guest_mem and is not identity-compared): the raw-guard scan
passes but the identity comparison could not preprocess the files, so identity coverage is NOT
verified. If no merge-base can be determined the check runs without `--base` and the row carries
`identity checks NOT run; not verified`. Files added after the base are not compared.

## Known gaps (NOT verified)
- Behaviour change (Android/Linux 64-bit, 4 KiB host pages): MEM_DECOMMIT of a mapped file view
  (VirtualFree on a MapViewOfFile range) is now refused with ERROR_INVALID_ADDRESS. Before, it
  succeeded (MADV_DONTNEED + PROT_NONE, the view stayed attached and re-read the file on
  recommit). `guest_mem_decommit` remaps anonymous memory, which would detach the view, so the
  4 KiB path now matches the existing 16 KiB path and Win32 VirtualFree(MEM_DECOMMIT) on views.
  ARM32 is unchanged. The heap page release is unchanged: one MADV_DONTNEED via `guest_mem_reset`.
- The Switch NRO prints a boot marker only; no gameplay, performance or compatibility claims.
- The emulator run used a **third-party** Ryujinx build (pinned by SHA-256); the owner must vet
  its provenance. Eden was not evaluated; exit 4 (emulator exits without marker) was not
  reproduced; no firmware was installed; real Switch hardware was not tested.
- Device `adb` run of `check_heap_release` was NOT verified; real 16 KiB-page hardware was NOT
  verified (only simulated 4 KiB and 16 KiB fixtures).
- Android NDK and desktop builds were NOT verified in the Linux environment (missing NDK and
  `pefile`; `build_desktop.py` fails in an unrelated step).
- Platform-guard identity checks are skipped on plain Linux (host headers and `__aarch64__`
  model unavailable), including `d3d9_shader.c` which also lacks the mojoshader header.
- No game data, keys or firmware are shipped or referenced: they are user-supplied, mounted
  read-only and never committed.
