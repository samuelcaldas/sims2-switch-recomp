# Switch M3 Memory Budget (Reproducible Calculation)

Generated reproducibly via `python3 tools/mem_budget.py` (parses `SWITCH_BACKING_POOL_BYTES` from `switch/platform/backing_config.h` and `M3_GAME_STACK_BYTES` from `switch/m3/src/m3_boot.h`).

## Components
| Component | Size (MiB / MB) | Source |
| :--- | ---: | :--- |
| Backing pool (`SWITCH_BACKING_POOL_BYTES`) | 768.00 MiB | `switch/platform/backing_config.h` |
| Host malloc (`host malloc 839 MB`) | 839.00 MB | `hw-run-20261204-223421` (`android/host/iostat.c:107`) |
| Game thread stack (`M3_GAME_STACK_BYTES`) | 64.00 MiB | `switch/m3/src/m3_boot.h` |
| Framebuffer (`1280x720x4x2`) | 7.03 MiB | `1280*720*4*2 / 1048576` |

## Two Readings (Open Question — Do Not Choose Without Measurement)
- **Reading A (sum, assuming `host malloc 839 MB` excludes backing pool):** `768.00 + 839.00 + 64.00 + 7.03 = 1678.03`
- **Reading B (already-included, assuming `host malloc 839 MB` already includes backing pool):** `839.00 + 64.00 + 7.03 = 910.03`

## Known Switch Limits
- **Applet Mode:** `sem fonte` (not measured on hardware in this repo).
- **Title Takeover:** `sem fonte` (not measured on hardware in this repo).

## Source Answer (`mallinfo().uordblks` vs `svcCreateCodeMemory`)
- `android/host/iostat.c:98,110`: `host malloc %.0f MB` prints `(double)host.uordblks / mb` from `mallinfo()`.
- `switch/platform/svc_port_libnx.c:228`: Switch backing pool uses `svcCreateCodeMemory(&handle, source, size)` (kernel code-memory SVC), not a direct `malloc()` tracked by `uordblks` (though if `source` itself comes from `memalign` in newlib heap, `uordblks` could overlap; exact `source` allocator is in `svc_port_libnx.c`).
