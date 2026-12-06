# Switch Roadmap: M3 to Playable Game

Status: **M3 spike, not playable** ([switch.md](switch.md)). Nothing in this repository proves gameplay, performance, or compatibility on Nintendo Switch. All emulator results are **EMULATOR-ONLY** (pinned Ryujinx 1.3.31, `SoftwarePageTable` mode, SVC fidelity unverified).

---

## Milestones (`M3 -> Playable`)

| Milestone | Scope | Verifiable Exit Criteria | Current Status |
| :--- | :--- | :--- | :--- |
| **M3 (Current Baseline)** | Host runtime spike, 128 MiB chunked `code_memory` backing (`SWITCH_CODEMEM_MAX_OBJECTS=8` / 1024 MiB pool, 2 of Atmosphere's 10 `KCodeMemory` slots left free; `backing_config.h`, branch `mem-256`), stored ZIP mount (`game.zmi`), GLES3 window bring-up | `SIMS2_SWITCH_FIRST_PRESENT frame=1` printed in 3/3 fresh emulator runs (`b526f5d`, 2 MiB baseline; proves `s2r_present()` was called at `s2r_core.c:793`, not swap/pixel success); `python3 tools/check_switch_all.py` passes | **EMULATOR-ONLY** (`b526f5d`, 3/3 Ryujinx runs). Hardware: **FAIL** (`hw-run-20261204-222734`, `hw-run-20261205-103050` on 2 MiB NRO); Rodada 3 (`debf8f22`, 64 MiB) **PENDING OWNER** |
| **M3-HW (Hardware Gate)** | Console boot, with the launch mode (title or applet) recorded by the owner (`docs/sot/switch-hardware-gate.md`), raw `SVC_FAIL` & `SIMS2_SWITCH_MEM` diagnostics, `440 Hz` `[debug] tone = true` check | Owner runs current `sims2_m3.nro` and records the launch mode, collects `tmp/switch-hw-logs/hw-run-*/` (`collect_hw_logs.py`), fills `docs/sot/switch-hardware-gate-results.md`, and observes `SIMS2_SWITCH_FIRST_PRESENT frame=1` + `SIMS2_SWITCH_TONE_DONE` on hardware | **PENDING OWNER** (`nao medido` on current NRO) |
| **M4 (Post-First-Frame, Input & Audio)** | Execution past `frame=1`, real-game controller/touch input, audio output, frame presentation loop | Sustained multi-frame render loop beyond `frame=1` without `SVC_FAIL`/fatal exit; verified input response and non-glitching audio on hardware | **nao medido** |
| **M5 (Gameplay & Persistence Soak)** | Menu -> CAS / Neighborhood / Lot load, `sdmc:/switch/sims2/userdata/` save/load, memory/handle budget soak | Successful save/reload round-trip to `userdata/` on SD card; extended play soak without exhausting 640 MiB / 10-chunk budget or host heap | **nao medido** |
| **M6 (Playable Gate)** | End-to-end console playability & cross-target parity | Owner-verified console play session (boot -> gameplay -> save/reload -> clean exit), all `check_switch_all.py` checks green, Android NDK identity verified | **nao medido** |

---

## Proven vs Not Proven (`nao medido`)

### Proven in Repository
- **M3 Emulator First Present Call (`EMULATOR-ONLY`):** `SIMS2_SWITCH_FIRST_PRESENT frame=1` was emitted in 3/3 Ryujinx runs at `b526f5d` with stored `game.zip` + `game.zmi` (`docs/sot/switch.md`). Because `android/render/s2r_core.c:788-793` calls `void_android_frame_presented()` unconditionally after `be->present()` (`s2r_gles.c:2304-2405`), this proves `s2r_present()` was called, not that `eglSwapBuffers` succeeded or a frame is visible.
- **Memory Budget Calculation (Code-Derived):** `tools/mem_budget.py` (`a41ed57`) computes `1024.00 MiB` backing pool (`8 * 128 MiB`, `SWITCH_CODEMEM_MAX_OBJECTS * SWITCH_CHUNK_BYTES == SWITCH_BACKING_POOL_BYTES`), `64.00 MiB` game stack (`M3_GAME_STACK_BYTES`), and `7.03 MiB` framebuffer (`1280x720x4x2`). Historically, `mallinfo().uordblks` (`host malloc 839 MB` in `hw-run-20261204-223421`) was measured on the older 768 MiB pool (`Reading B: 910.03 MiB`, `docs/sot/switch-mem-budget.md`).
- **Hardware Kit Staging & Log Collection (Host Tests):** `tools/package_switch_sdcard.py` and `tools/collect_hw_logs.py` verified on host (`check_switch_hardware_kit.py`, 10 tests).
- **Diagnostics & `errno` Propagation (Host Tests):** `guest_mem_switch` preserves provider `errno` and emits `SVC_FAIL` / `SIMS2_SWITCH_MEM` markers (host-tested; `docs/sot/switch-hardware-gate-results.md`).
- **Console Runs 2026-12-06 (`docs/sot/switch-hw-run-20261206.md`, owner-run, verdict the owner's):** with the IPC guard NRO (`2ae082b`, then `13d875c`) no Atmosphere fatal screen appeared; the second run reached the neighbourhood selection screen (owner screenshot) and logged about 27 fps there (`[gl] frame` lines, NOT a gameplay or performance claim). The block-cache fix E10 was confirmed in the log. No control worked in that run; the cause was found and a fix is in branch `input-thread` (UNVERIFIED on the console).
- **Console Run 2026-12-05 (`docs/sot/switch-hw-run-20261205.md`):** Launcher, ZIP mount (7648 files), registry, and 15 packs ran; then `SVC_FAIL svcCreateCodeMemory result=0xce01` (`KernelError_ResourceExhausted`) at `chunk=0x3DD4800000 live=10 budget=384 free=374` (`mprotect commit A0000000+0120F000 failed: I/O error`). Not the first commit (`live=10` mapped); the applet-vs-title memory hypothesis is not supported by this log.

### Not Proven / `nao medido`
- **Current-NRO `SVC_FAIL` Root Cause (Answered in Rodada 2; `MapOwner` 64 MiB Pending Rodada 3):** `tmp/switch-hw-logs/hw-run-20261205-104451/sims2-log.txt` (Rodada 2, `NRO 500d059`) measured `SIMS2_CM_PROBE_2M count=10 result=0xce01` (create-only) and `SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01`, proving hypothesis (A) (kernel limit of 10 live `CodeMemory` objects) and ruling out (B) (`SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0x0`). Single `20 MiB` and `64 MiB` `svcCreateCodeMemory` calls returned `0x0`, while `svcControlCodeMemory(MapOwner)` at `64 MiB` is **not yet measured** (Rodada 3 kit `debf8f22` `PENDING OWNER`).
- **Applet Mode vs Title Takeover RAM Limits:** `nao medido` — neither limit has been measured on hardware in this repo (`docs/sot/switch-mem-budget.md`).
- **Actual Console Memory Footprint (`Reading A` 1678.03 MiB vs `Reading B` 910.03 MiB):** `nao medido` — `Reading B` is derived from source code (`uordblks` vs `aligned_alloc`), not measured separately on hardware with the current NRO.
- **`svcCreateCodeMemory` / `svcControlCodeMemory` Hardware Constraints:** `nao medido` — `MapOwner` permissions, page alignment, `hbloader` capabilities, and `0xA0000000` region requirements have no verified primary-source or hardware measurement in the repo (`docs/sot/switch-mem-budget.md`).
- **Frame Content & Anything After `frame=1`:** the emulator gate stops at `SIMS2_SWITCH_FIRST_PRESENT frame=1` (`nao medido` there); on the console the owner's 2026-12-06 run reached the neighbourhood selection screen (screenshot), but nothing past it is known.
- **Rendering Correctness, FPS & Performance:** `nao medido` as a claim. Logged numbers exist for one screen (27 fps at the selection screen, game thread waiting about 78% of the frame for the render thread, 410 s start-up screen; `docs/sot/switch-hw-run-20261206.md`, `docs/sot/switch-cpu-cores.md`). Using every core efficiently is a standing requirement (ADR 0011).
- **Real-Game Input & Audio on Hardware:** audio `nao medido` (hardware 440 Hz tone test `PENDING OWNER`; audio was off in the 2026-12-06 runs). Input: tried on the console on 2026-12-06 and no control worked; fix in branch `input-thread`, UNVERIFIED.
- **Save/Load Persistence (`sdmc:/switch/sims2/userdata/`):** `nao medido` on hardware.
- **Gameplay & Compatibility:** `nao medido`.
- **Android NDK Identity Build:** `nao medido` (`NOT RUN`; `check_switch_m3_identity.py` is a desktop preprocessor check only).

---

## Blocking Open Questions for M3-HW (Ordered, No Conclusions)

| Order | Open Question | Data That Answers It | Producer |
| :--- | :--- | :--- | :--- |
| 1 | What build, environment, and launch mode are running on the physical console? | `SIMS2_SWITCH_BUILD` in `sims2-log.txt` (the `SIMS2_SWITCH_ENV` serial heuristic was removed on 2026-12-05 at the owner's request) (via `tools/collect_hw_logs.py`) and recorded model, Horizon OS firmware, Atmosphere version, and launch mode (Title Takeover or Applet) in `docs/sot/switch-hardware-gate-results.md` (Rodada 2 logged `BUILD sha=500d059`, `ENV=emulator-or-blanked` from masked `XAW*** len=14`; launch mode still not recorded) | `owner` (console run + log collection + results form); `agent` (stages current kit if needed) |
| 2 | How much memory is available and used at startup under the recorded launch mode, and which budget reading (`Reading A` vs `Reading B` in `docs/sot/switch-mem-budget.md`) holds on hardware? | `SIMS2_SWITCH_MEM total=3343908864 used=3339763712 limit=0 cur=0` (`3.11 GiB` total) observed in Rodada 2 (`docs/sot/switch-hw-run-20261205.md`); launch mode still unrecorded and `Reading A` vs `B` during game commit not yet re-measured | `owner` (console run + `collect_hw_logs.py`); `agent` (compares log bytes against `tools/mem_budget.py`) |
| 3 | **ANSWERED (Rodada 2, `docs/sot/switch-hw-run-20261205.md`):** Why did `svcCreateCodeMemory` return `0xce01` at `live=10`? | `SIMS2_CM_PROBE_2M count=10 result=0xce01` and `SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01` confirm the kernel refuses the 11th live `CodeMemory` object even in create-only; `0xF000` (`result=0x0`), `20 MiB` (`result=0x0`), and `64 MiB` (`result=0x0`) all succeed creation | **Answered** (`Rodada 2`) |
| 4 | **ANSWERED for 2 MiB & `0xF000` (Rodada 2); open for large `MapOwner`:** Do Horizon OS / `hbloader` constraints allow mapping `CodeMemory` chunks on hardware? | `2 MiB` (up to 10 live objects) and `0xF000` (`SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0x0`) map via `MapOwner`; `svcControlCodeMemory(MapOwner)` on a single `20 MiB` / `64 MiB` object is **not yet measured** | `agent` (probe `MapOwner` on large object); `owner` (console run) |
| 5 | Does the current `sims2_m3.nro` reach `SIMS2_SWITCH_FIRST_PRESENT frame=1` and `SIMS2_SWITCH_TONE_DONE` (`[debug] tone = true`) on physical hardware? | `SIMS2_SWITCH_FIRST_PRESENT frame=1` and `SIMS2_SWITCH_TONE_DONE` in `sims2-log.txt` plus owner visual/audible check in `docs/sot/switch-hardware-gate-results.md` | `owner` (console run + `collect_hw_logs.py` + results form) |
| 6 | Is `switch_utc_offset_seconds` returning `0` (UTC offset 0) accepted for M3-HW? | Explicit owner acknowledgement recorded in `docs/sot/switch.md` / `docs/sot/switch-hardware-gate-results.md` | `owner` |
