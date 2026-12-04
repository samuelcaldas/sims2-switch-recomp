# ADR 0007: Nintendo Switch Link Headroom Analysis

- **Status:** Accepted
- **Date:** 2026-12-04
- **Branch:** `switch-link-headroom`

## Context

AArch64 `bl` instructions have a +-128 MiB (`0x8000000` bytes) branch reach.
In the M3 Switch build (`build/switch/m3/sims2_m3.nro`), the generated game code
plus host runtime links into `.text` at `137,646,704` bytes (`131.27 MiB`),
which is `3.27 MiB` past the 128 MiB boundary (`headroom_mib = -3.27 MiB`).

## Tooling & Gate

- Added `tools/switch_link_report.py` (stdlib-only) to parse GNU ld `.map` files
  and report `.text` size, 128 MiB boundary headroom, veneer symbol count, and
  the largest functions.
- Added `tools/check_switch_link_report.py` (host unit tests on a fixture map,
  automatically discovered by `tools/check_switch_all.py`).
- Gate threshold: `MIN_HEADROOM_MIB = -5.0` in `tools/switch_link_report.py`. This is a **regression guard**, not a hardware or linker
  limit: the baseline is -3.27 MiB and the link succeeds there, so the guard fails if `.text` grows by more than about 1.7 MiB.
  Raise it only after a link and emulator run prove the larger size (record it here).

## Measurements

| Variant | `.text` (bytes) | `.text` (MiB) | Headroom (MiB) | NRO Size (bytes) | NRO SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Baseline (`main` @ `2ee30a2`) | 137,646,704 | 131.27 | -3.27 | 146,880,709 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` |
| `+ -Wl,--gc-sections` | 137,646,704 | 131.27 | -3.27 | 146,880,709 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` |

## What the metric means (corrected 2026-12-04)
"Headroom" here is `128 MiB - .text size`, an informational distance, **not** the real overflow limit. The M3 link already has `.text` past
128 MiB with zero `relocation truncated to fit` (ADR 0004: 344 linker veneers, no failure), because ld inserts veneers for far `bl`
targets. The earlier statement "about 10 MiB of headroom" (in project notes) is **not supported** by this measurement and should be
treated as UNVERIFIED. The true limit (the size at which a call or reference cannot be veneered, or ld stub groups fail) has not been found;
finding it needs a build with deliberately more code. Measured before the audio, input and INI work merged (baseline `2ee30a2`); the
numbers must be re-measured on the current `main`.

## Findings

1. Adding `-Wl,--gc-sections` to `M3_LINK=1` in `switch/Makefile` produced a
   byte-for-byte identical NRO (`18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296`),
   confirming that `switch.specs` / `switch_rules` already enables section GC
   for M3 links.
2. The largest functions in `.text` are generated functions (`sub_A058BC50` at
   439,528 bytes, `sub_A0C31AA2` at 243,136 bytes, `sub_A0C31A9E` at 243,084
   bytes).
3. Further headroom gains require cold-module `-Os`/`-O1` compilation or
   text-section clustering, tracked separately.
