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
