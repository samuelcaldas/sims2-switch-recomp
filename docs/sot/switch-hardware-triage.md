# Switch Hardware Triage Guide (Console Testing)

> **Status:** Spike, not playable. Every claim below is either **VERIFIED-SOURCE** (`file:line`) or **UNVERIFIED** (not yet observed on retail Switch hardware).

## 1. Observable Console Outcomes

| Observable Outcome | Probable Cause in Code | Owner Action |
| :--- | :--- | :--- |
| **Console text screen for ~2s (`show_failure`), then exits to hbmenu; `sims2-status.txt` written on SD** | `launcher_prepare` failed (missing `sims2.ini` data, missing game zip/index/folder, or unsupported edition). `startup_failed` writes `sims2-status.txt` and calls `show_failure` (`consoleInit`, 2s loop, `consoleExit`) before returning `false` to `main` (`return 1`). **VERIFIED-SOURCE:** `switch/launcher/startup_libnx.c:show_failure` (`L25-35`), `switch/launcher/startup_libnx.c:startup_failed` (`L37-53`), `switch/launcher/preflight.c:launcher_prepare` (`L19-31`), `switch/m3/src/main.c:main` (`L99-100`). | Read `sims2-status.txt` in `LAUNCHER_ROOT` (`sdmc:/switch/sims2/`), fix the missing/invalid path in `sims2.ini`, and re-test. |
| **Immediate exit to hbmenu with NO `sims2-status.txt` and NO console message** | `file_system_posix_init` failed before `launcher_prepare`, OR `config.data == LAUNCHER_ZIP` failed `open(M3_GAME_ZIP, O_RDONLY)` after `launcher_startup` succeeded. **VERIFIED-SOURCE:** `switch/launcher/startup_libnx.c:launcher_startup` (`L59-60`), `switch/m3/src/main.c:main` (`L103-107`). | Verify SD card is mounted and `LAUNCHER_ROOT` / `M3_GAME_ZIP` is readable. |
| **Black screen, no return to hbmenu, or hang after launch** | `m3_boot_run` started `game_thread` (`64 MiB` stack) and entered `run_heartbeat` (`heartbeat_run(&heartbeat, UINT32_MAX)`), while `void_game_main` has not yet reached `SIMS2_SWITCH_FIRST_PRESENT frame=1` or stalled in host/guest init. **VERIFIED-SOURCE:** `switch/m3/src/main.c:main` (`L110-112`), `switch/m3/src/main.c:run_heartbeat` (`L84-88`), `switch/m3/src/m3_boot.c:m3_boot_run` (`L25-36`), `switch/runtime/switch_milestone.c:switch_milestone_first_present` (`L128`). | Wait ~15-30s; if still black, force-close via HOME button (if responsive) or power-hold, and note whether the console stayed responsive. |
| **Immediate return to hbmenu after `SIMS2_SWITCH_BOOT_OK` (no visible error)** | `m3_boot_run` failed at `bind_memory` (`guest_mem_switch_bind` returned non-zero, e.g. possible insufficient memory — Applet Mode limit is `hipotese, nao medido`) or `start_game_thread` (`threadCreate`/`threadStart` failed), calling `fail_stage` and returning to `main` (`return 0`). **VERIFIED-SOURCE:** `switch/m3/src/m3_boot.c:m3_boot_run` (`L28-35`), `switch/m3/src/m3_boot.c:fail_stage` (`L14-18`), `switch/m3/src/main.c:bind_memory` (`L31-34`), `switch/m3/src/main.c:start_game_thread` (`L44-54`). | Record launch mode and `SIMS2_SWITCH_MEM`; if launched via Applet Mode, test Title Takeover (`hipotese, nao medido`) and compare logs. |

---

## 2. Applet Mode vs. Title Takeover

- **Detection:** `probe_window.c` logs `appletGetAppletType()`. **VERIFIED-SOURCE:** `switch/probe/src/probe_window.c:82`.
- **Memory & Failure Behavior:** `m3_boot_run` requires `bind_memory` (`guest_mem_switch_bind(svc_port_libnx(), POOL_PAGES)`) and `start_game_thread` (`threadCreate` with `M3_GAME_STACK_BYTES`). If memory is insufficient (Applet Mode cap is `hipotese, nao medido`), `bind_memory` or `start_game_thread` returns non-zero, `fail_stage` emits `host-stage-failed`, and `main` exits cleanly back to hbmenu. **VERIFIED-SOURCE:** `switch/m3/src/main.c:bind_memory` (`L31-34`), `switch/m3/src/main.c:start_game_thread` (`L44-54`), `switch/m3/src/m3_boot.c:m3_boot_run` (`L28-35`). Exact free-RAM threshold on retail Horizon OS is **UNVERIFIED** (`nao medido`).

---

## 3. What to Bring Back (Template for `docs/sot/switch-hardware-gate-results.md`)

Bring back:
1. `sims2-status.txt` (if present on SD).
2. Photo of the console screen (if any text or rendering appears).
3. Brief description of what happened (booted, black screen, hung, returned to hbmenu, Applet vs. Title Takeover).

```markdown
## Console Run — YYYY-MM-DD
- **NRO:** `sims2_m3.nro` (sha256: `<sha256>`)
- **Launch Mode:** Title Takeover / Applet Mode
- **Outcome:** <black screen | returned to hbmenu | console error | rendered>
- **`sims2-status.txt`:** <none | paste contents>
- **Photo / Notes:** <description>
```
