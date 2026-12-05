# Switch Environment Detection (`SIMS2_SWITCH_ENV`)

## Tested Signal (`setsysGetSerialNumber`)
- **Ryujinx 1.3.31 (VERIFIED in job `20261204-224046-3ac85b`, EMULATOR-ONLY):**
  - Emitted: `SIMS2_SWITCH_ENV_SIGNAL serial=RYU*** len=14`
- **Classification (`switch_env_detect` in `switch/runtime/switch_build_id.c`):**
  - `NULL` or empty `""` -> `unknown`
  - Prefix `"RYU"` -> `emulator-or-blanked` (notes Atmosphere `blank_prodinfo` / spoofed serial ambiguity). `"XAW00000000000"` / `"XAJ00000000000"` are **UNVERIFIED** (not measured).
  - Other non-empty serial -> `console` (**UNVERIFIED** on physical hardware until tested on retail console).
