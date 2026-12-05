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
