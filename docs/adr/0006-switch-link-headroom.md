# ADR 0006: Nintendo Switch Link Headroom Analysis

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
- Gate threshold: `MIN_HEADROOM_MIB = -10.0` in `tools/switch_link_report.py`.

## Measurements

| Variant | `.text` (bytes) | `.text` (MiB) | Headroom (MiB) | NRO Size (bytes) | NRO SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Baseline (`main` @ `2ee30a2`) | 137,646,704 | 131.27 | -3.27 | 146,880,709 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` |
| `+ -Wl,--gc-sections` | 137,646,704 | 131.27 | -3.27 | 146,880,709 | `18ae5f086d860c2a536f3d0191f9aa51c6c223d841aa004ff1ccaf551a038296` |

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
