# ADR 0009: Android Verification Environment on Linux

- **Status:** Accepted (host-runnable subset verified; full NDK Docker build pending)
- **Date:** 2026-12-04
- **Branch:** `android-verification-env`

## Context

`tools/check_platform_guards.py` skips identity checks on x86 Linux hosts
(`#error "This header is the ARM runtime model; x86 builds use native/recomp_types.h"`),
and `tools/build_android.py` targets Windows-hosted NDK paths.

## Decisions

1. **Pinned Dockerfile (`docker/android-verify/Dockerfile`)**:
   - Base: `ubuntu:24.04` pinned by digest.
   - NDK: `r27c` (`27.2.12479018`) from `dl.google.com` with SHA-256 verification.
2. **Host gate (`tools/check_android_verify.py`)**:
   - Docker-gated (`SKIPPED:` with reason when Docker is unreachable).
   - Runs `check_zig_build.py`, `check_memory_metadata.py`, `check_vm_host_pages.py`,
     `check_signal_chain.py`, and `check_guest_mem_routing.py`.

## Results (VERIFIED on Linux host)

| Check | Status | Notes |
| --- | --- | --- |
| `check_zig_build.py` | PASS | Verified on host |
| `check_guest_mem_routing.py` | PASS | Verified on host |
| `check_memory_metadata.py` | SKIPPED | Windows-only (`clang.exe` + `ctypes.windll`) |
| `check_vm_host_pages.py` | SKIPPED | Windows-only (`clang.exe` + `ctypes.windll`) |
| `check_signal_chain.py` | SKIPPED | Windows-only (`clang.exe` + `ctypes.windll`) |
| `check_platform_guards.py` (identity) | SKIPPED | Needs ARM64 NDK target compile |
