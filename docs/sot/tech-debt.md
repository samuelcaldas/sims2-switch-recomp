# Technical Debt: Oversized `tools/*.py` Modules & Functions

Measured reproducibly via `python3 tools/measure_size.py` against `CLAUDE.md` limits (`module < 200` lines, `fn <= 15` lines).

## Top 10 Modules (`>= 200` lines)
| Module | Lines |
| :--- | ---: |
| `check_touch.py` | 1539 |
| `build_android.py` | 1522 |
| `check_audio_streaming.py` | 1095 |
| `common_functions.py` | 1050 |
| `check_normalmap_differential.py` | 785 |
| `check_window_search.py` | 664 |
| `liftlib.py` | 658 |
| `check_rgb24_native.py` | 570 |
| `check_touch_context.py` | 562 |
| `lift_sims2.py` | 543 |

## Top 10 Functions (`> 15` lines)
| Function | Lines |
| :--- | ---: |
| `check_touch_context.py:main` | 547 |
| `build_android.py:main` | 350 |
| `check_window_search.py:run` | 316 |
| `check_modal_fit.py:main` | 249 |
| `check_catalog_bound.py:main` | 242 |
| `check_pack_disable.py:main` | 218 |
| `build_game_apk.py:main` | 218 |
| `check_widget_swipe.py:main` | 208 |
| `check_window_snapshots.py:exercise` | 204 |
| `check_rgb24_native.py:compare` | 204 |

## Resolved Since `9d5691b` (By Commit, `> 15` Lines -> `<= 15` Lines)

The top 10 modules and top 10 functions above are unchanged from `9d5691b`. The following smaller functions were removed from the `> 15` lines set:

| Commit | File & Function |
| :--- | :--- |
| `efaff5d` | `tools/check_determinism.py:main` |
| `6dacd63` | `tools/check_docker_config.py:validate_compose_hardening` |
| `e5e71c1` | `tools/check_switch_docs.py:main` |
| `ae8dd9a` | `tools/check_switch_m2_selftest.py:run_test` |
| `19b1cb2` | `tools/tq_daemon.py:ensure_daemon` |
| `c919e31` | `tools/tq_watch.py:watch` |
| `5038678` | `tools/tq_print_config.py:claude_entries` |
| `a52eb17` | `tools/tq_parsers.py:parse_build_generated` |
| `ee3bf4c` | `tools/check_switch_link_report.py:test_gate_fails_when_headroom_below_threshold` |
| `69d08d0` | `tools/ncat_model_hook.py:main` |
| `cf97906` | `tools/mem_budget.py:compute_budget` |
| `9afeeb4` | `tools/measure_size.py:measure` |
| `9f80ef1` | `tools/collect_hw_logs.py:main` |

## Top 5 Oversized Files in `switch/` and `tools/` (Measured vs `CLAUDE.md`: module `< 200`L, fn `<= 15`L)

### `switch/` (`*.c`, `*.h`, measured via `wc -l` + top-level brace scan)
| File | Lines | Functions `> 15`L | Max Function |
| :--- | ---: | ---: | :--- |
| `switch/tests/touch_recognizer_multi_check.c` | 555 | 17 | `main` (30L) |
| `switch/tests/neighborhood_recovery_check.c` | 460 | 15 | `check_load_validation` (42L) |
| `switch/m3/src/main.c` | 447 | 9 | `main` (84L) |
| `switch/tests/touch_recognizer_check.c` | 425 | 10 | `main` (26L) |
| `switch/platform/guest_mem_switch.c` | 423 | 6 | `map_chunk` (21L) |

### `tools/` (`*.py`, measured via `wc -l` + `ast.parse`)
| File | Lines | Functions `> 15`L | Max Function |
| :--- | ---: | ---: | :--- |
| `tools/check_touch.py` | 1539 | 1 | `main` (61L) |
| `tools/build_android.py` | 1522 | 20 | `main` (350L) |
| `tools/check_audio_streaming.py` | 1095 | 15 | `test_snd_driver_probe_open_close_and_latency` (57L) |
| `tools/common_functions.py` | 1050 | 13 | `outline_staged` (140L) |
| `tools/check_normalmap_differential.py` | 785 | 12 | `compare` (62L) |

### Proposed Refactoring Order
1. **Host-testable `switch/tests/*_check.c`** (`touch_recognizer_multi_check.c`, `neighborhood_recovery_check.c`, `touch_recognizer_check.c`): split into fixture/data + focused test helpers (`<= 15L`); zero hardware risk.
2. **`switch/platform/guest_mem_switch.c`** (after M3-HW `CodeMemory` backing settles): split chunk/mapping helpers (`map_chunk` 21L) and separate file-bounce helpers, gated by `check_guest_mem_switch.py`.
3. **`tools/check_touch.py`**: extract fixture tables and split `main` (61L) — only 1 function `> 15L`.
4. **`tools/check_normalmap_differential.py` & `tools/check_audio_streaming.py`**: split differential/streaming test suites per test group.
5. **`tools/common_functions.py` & `tools/build_android.py`**: split shared lifting/build stages after isolating callers.
6. **`switch/m3/src/main.c`** (last): devkitA64-only entrypoint; defer until after M3-HW probes stabilize.
