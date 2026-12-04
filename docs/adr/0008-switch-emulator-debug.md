# ADR 0008: Switch Emulator Debugging Tools

- **Status:** Proposed / Accepted for host tooling
- **Date:** 2026-12-04
- **Branch:** `switch-emulator-debug`

## Context

Switch emulator runs (`sims2-switch-emulator`, Ryujinx 1.3.31 under Xvfb + llvmpipe)
have no `adb`. Debugging relies on `svcOutputDebugString` (`SIMS2_SWITCH_*`),
SDMC logs, scripted `input.txt`, and post-mortem symbolization.

## Decisions

1. **Output directory (`--out DIR`)**: `tools/run_switch_emulator.py` accepts
   `--out DIR` to collect run metadata JSON and filtered `SIMS2_`/error logs
   (never key or firmware paths).
2. **Scripted input (`--input-script FILE`)**: `tools/run_switch_emulator.py`
   accepts `--input-script FILE` to stage a frame-indexed `input.txt` into the
   emulated SDMC tree.
3. **Opt-in screenshot capture (`--capture`)**: `docker/emulator/Dockerfile.capture`
   derives from `sims2-switch-emulator` to add `imagemagick` + `x11-apps`
   (`xwd`/`import`) without modifying the pinned base image.
4. **Guest fault symbolization (`tools/switch_symbolize.py`)**: Maps
   `SIMS2_SWITCH_STOP fatal rc=... caller=+0x...` offsets to `.text` symbols
   using the GNU ld `.map` file (host-tested in `tools/check_switch_symbolize.py`).
5. **Ryujinx GDB stub**: Headless `aarch64-none-elf-gdb` attachment inside the
   container is **UNVERIFIED** until tested against a live container.
