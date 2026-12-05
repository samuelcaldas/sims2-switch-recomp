# Switch Roadmap: M3 to Playable Game

Status: **M3 spike, not playable** ([switch.md](switch.md)). Nothing in this repository proves gameplay, performance, or compatibility on Nintendo Switch. All emulator results are **EMULATOR-ONLY** (pinned Ryujinx 1.3.31, `SoftwarePageTable` mode, SVC fidelity unverified).

---

## Milestones (`M3 -> Playable`)

| Milestone | Scope | Verifiable Exit Criteria | Current Status |
| :--- | :--- | :--- | :--- |
| **M3 (Current Baseline)** | Host runtime spike, 2 MiB chunked `code_memory` backing (384-handle / 768 MiB pool), stored ZIP mount (`game.zmi`), GLES3 window bring-up | `SIMS2_SWITCH_FIRST_PRESENT frame=1` printed in 3/3 fresh emulator runs (exit 0); `python3 tools/check_switch_all.py` passes | **EMULATOR-ONLY** (`b526f5d`, 3/3 Ryujinx runs). Hardware: **FAIL** (`hw-run-20261204-222734` on older NRO) |
| **M3-HW (Hardware Gate)** | Console boot, with the launch mode (title or applet) recorded by the owner (`docs/sot/switch-hardware-gate.md`), raw `SVC_FAIL` & `SIMS2_SWITCH_MEM` diagnostics, `440 Hz` `[debug] tone = true` check | Owner runs current `sims2_m3.nro` and records the launch mode, collects `tmp/switch-hw-logs/hw-run-*/` (`collect_hw_logs.py`), fills `docs/sot/switch-hardware-gate-results.md`, and observes `SIMS2_SWITCH_FIRST_PRESENT frame=1` + `SIMS2_SWITCH_TONE_DONE` on hardware | **PENDING OWNER** (`nao medido` on current NRO) |
| **M4 (Post-First-Frame, Input & Audio)** | Execution past `frame=1`, real-game controller/touch input, audio output, frame presentation loop | Sustained multi-frame render loop beyond `frame=1` without `SVC_FAIL`/fatal exit; verified input response and non-glitching audio on hardware | **nao medido** |
| **M5 (Gameplay & Persistence Soak)** | Menu -> CAS / Neighborhood / Lot load, `sdmc:/switch/sims2/userdata/` save/load, memory/handle budget soak | Successful save/reload round-trip to `userdata/` on SD card; extended play soak without exhausting 768 MiB / 384-chunk budget or host heap | **nao medido** |
| **M6 (Playable Gate)** | End-to-end console playability & cross-target parity | Owner-verified console play session (boot -> gameplay -> save/reload -> clean exit), all `check_switch_all.py` checks green, Android NDK identity verified | **nao medido** |

---

## Proven vs Not Proven (`nao medido`)

### Proven in Repository
- **M3 Emulator First Present (`EMULATOR-ONLY`):** `SIMS2_SWITCH_FIRST_PRESENT frame=1` reached in 3/3 Ryujinx runs at `b526f5d` with stored `game.zip` + `game.zmi` (`docs/sot/switch.md`).
- **Memory Budget Calculation (Code-Derived):** `tools/mem_budget.py` computes 768.00 MiB backing pool (`SWITCH_BACKING_POOL_BYTES`), 64.00 MiB game stack (`M3_GAME_STACK_BYTES`), 7.03 MiB framebuffer (`1280x720x4x2`), and notes `mallinfo().uordblks` (`host malloc 839 MB` in `hw-run-20261204-223421`) includes the 768 MiB `aligned_alloc` pool (`Reading B: 910.03 MiB`, leaving ~71 MiB on host heap; `docs/sot/switch-mem-budget.md`).
- **Hardware Kit Staging & Log Collection (Host Tests):** `tools/package_switch_sdcard.py` and `tools/collect_hw_logs.py` verified on host (`check_switch_hardware_kit.py`, 10 tests).
- **Diagnostics & `errno` Propagation (Host Tests):** `guest_mem_switch` preserves provider `errno` and emits `SVC_FAIL` / `SIMS2_SWITCH_MEM` markers (host-tested; `docs/sot/switch-hardware-gate-results.md`).
- **Early Console Launcher/ZIP Step (Older NRO):** `hw-run-20261204-222734` showed launcher, ZIP mount (7648 files), registry, and 15 packs ran on physical console before failing at `mprotect commit A0000000+0120F000` (`guest committed 0`).

### Not Proven / `nao medido`
- **Current-NRO Hardware Run & `SVC_FAIL` Root Cause:** `nao medido` — `hw-run-20261204-222734` used an older NRO without `SVC_FAIL` / `SIMS2_SWITCH_MEM` / live-chunk counts, so the Horizon OS `Result` for the first-chunk commit failure is unknown.
- **Applet Mode vs Title Takeover RAM Limits:** `nao medido` — neither limit has been measured on hardware in this repo (`docs/sot/switch-mem-budget.md`).
- **Actual Console Memory Footprint (`Reading A` 1678.03 MiB vs `Reading B` 910.03 MiB):** `nao medido` — `Reading B` is derived from source code (`uordblks` vs `aligned_alloc`), not measured separately on hardware with the current NRO.
- **`svcCreateCodeMemory` / `svcControlCodeMemory` Hardware Constraints:** `nao medido` — `MapOwner` permissions, page alignment, `hbloader` capabilities, and `0xA0000000` region requirements have no verified primary-source or hardware measurement in the repo (`docs/sot/switch-mem-budget.md`).
- **Frame Content & Anything After `frame=1`:** `nao medido` — emulator gate stops at `SIMS2_SWITCH_FIRST_PRESENT frame=1`.
- **Rendering Correctness, FPS & Performance:** `nao medido`.
- **Real-Game Input & Audio on Hardware:** `nao medido` (hardware 440 Hz tone test `PENDING OWNER`).
- **Save/Load Persistence (`sdmc:/switch/sims2/userdata/`):** `nao medido` on hardware.
- **Gameplay & Compatibility:** `nao medido`.
- **Android NDK Identity Build:** `nao medido` (`NOT RUN`; `check_switch_m3_identity.py` is a desktop preprocessor check only).
