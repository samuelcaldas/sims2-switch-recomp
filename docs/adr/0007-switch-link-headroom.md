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
| Baseline (`main` @ `b8fce66`, audio+input+INI) | 137,669,168 | 131.29 | -3.29 | 146,913,477 | `24f4cb53dc033f680072304a08da535657c1a9f84c2035eb0d8b498869e717f5` |
| Synth `+4 MiB` `.text` (NOPs, `-u`) | ~141,863,472 | ~135.29 | ~-7.29 | 151,107,781 | `b8b3e769192b4e7ce4a7eeeed704a225bf4d871360e68adc0c84604662981d72` |
| Synth `+8 MiB` `.text` (NOPs, `-u`) | ~146,057,776 | ~139.29 | ~-11.29 | 155,302,085 | `e469c344c9a7337b8d2615b4d2f0c632868a0fc0f4622f4c54499f0611d3d944` |
| Synth `+16 MiB` `.text` (NOPs, `-u`) | ~154,446,384 | ~147.29 | ~-19.29 | 163,690,693 | `ebd8c8a4cebb8232ab8004b94a38f2e47f22a4e43f1a8057de872d8d750a3539` |

## What the metric means (corrected 2026-12-04)
"Headroom" here is `128 MiB - .text size`, an informational distance, **not** the real overflow limit. The M3 link already has `.text` past
128 MiB with zero `relocation truncated to fit` (ADR 0004: 344 linker veneers, no failure), because ld inserts veneers for far `bl`
targets. The earlier statement "about 10 MiB of headroom" (in project notes) is **not supported** by this measurement and should be
treated as UNVERIFIED. The true limit (the size at which a call or reference cannot be veneered, or ld stub groups fail) has not been found;
finding it needs a build with deliberately more code. The first two rows were measured before the audio, input and INI work merged (baseline `2ee30a2`); the later rows are on `b8fce66` (re-measured).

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

4. **Synthetic probes (link only).** Padding of +4, +8 and +16 MiB of NOP `.text` (kept with `-Wl,-u,sims2_synth_pad`, a probe-only
   Makefile edit that was removed before merge) linked without `relocation truncated to fit` or a stub-group failure, up to about
   147.29 MiB of `.text`. NRO sizes and SHA-256 are measured; the `.text` and headroom figures for the probe rows are derived
   (baseline plus the pad, marked `~`), not read from each map file.
5. **Conclusion and limits (UNVERIFIED beyond what is stated).** The true overflow limit was **not found**: it is above +16 MiB of
   extra `.text`. The `-5 MiB` regression guard (`MIN_HEADROOM_MIB`) is therefore very conservative; it is a guard against unnoticed
   growth, not a hardware limit. The probes only inflate a separate pad section, so they do not stress call distances between real
   generated functions the way growth inside the generated code would; they were not run in the emulator, so nothing is claimed about
   the padded NROs running. The probe job logs were produced through the test queue (`tools/tq.py`).
