# Switch M3 Memory Budget (Reproducible Calculation)

Generated reproducibly via `python3 tools/mem_budget.py`.

## Predicted M3 Memory Usage by Component
| Component | Size (MiB) | Source |
| :--- | ---: | :--- |
| Backing pool (`SWITCH_BACKING_POOL_BYTES`) | 768.00 | `switch/platform/backing_config.h` |
| Host malloc / NRO ELF (`~839 MB` in hw log) | 800.00 | `docs/sot/switch-hardware-gate-results.md` |
| Game thread stack (`M3_GAME_STACK_BYTES`) | 64.00 | `switch/m3/src/main.c` |
| Framebuffer (`1280x720x4x2`) | 7.03 | `1280*720*4*2 / 1048576` |
| **Total Predicted** | **1639.03** | Sum of components above |

## Known Switch Limits
- **Applet Mode:** `sem fonte` (not measured on hardware in this repo).
- **Title Takeover:** `sem fonte` (not measured on hardware in this repo).
