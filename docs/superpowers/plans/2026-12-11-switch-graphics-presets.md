# Switch graphics presets Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `sims2.ini` names the game's graphics options per mode (a preset, any single option, or both) and the Switch applies the active mode's options live through the game's own option manager, at the start and at every docking change.

**Architecture:** Pure C modules, host-tested with fakes: the option table, presets and INI keys (`switch/launcher`), and the request/apply state machine (`switch/host`). Two thin Switch-only pieces connect them: the applet hook in `live_profile_libnx.c` stores an atomic request, and a Switch-only port in `android/host/sims2_settings.c` makes the guest calls Android's Minimal Graphics already makes, driven from `s2_fit_tick` next to `switch_apply_display_profile`.

**Tech Stack:** C11 with `-Wall -Wextra -Werror`; host probes (`tools/check_switch_host_layer.py`, `tools/check_switch_launcher.py`); a Python static wiring check; the test queue (`python3 tools/tq.py`).

**Spec:** `docs/superpowers/specs/2026-12-10-switch-graphics-presets-design.md` (approved by the owner 2026-12-11; its tables are the single source for every value below).

## Global Constraints
- Work only in worktree `.worktrees/graphics-presets`, branch `graphics-presets`; one commit per task; never merge into `main`; report branch + SHA to `claude-5631`.
- Every `android/**` addition sits under `#if VOID_PLATFORM_IS_SWITCH`; `python3 tools/check_switch_m3_identity.py` stays SAME.
- Functions of 15 lines or fewer, modules under 200 lines (`ini_parse.c` has 147, `ini_values.c` 168: new key code goes in new modules), `-Werror`.
- TDD: write the test, run it RED, record the failing line in the commit message, then implement. New tracked paths pass `git check-ignore -v <path>` as allowed (`switch/**/*.c|h`, `tools/**/*.py`, `docs/**/*.md` are); never `git add -f`.
- Slow jobs (`check_all`, link, emulator) only through `python3 tools/tq.py`, never from the main checkout; do not edit tracked files in the worktree while a queue job on it runs.
- No keys, firmware, `.nro`, game data or EXE/DLL committed. The Switch port is a spike: never claim gameplay or performance; label statements EMULATOR-ONLY, UNVERIFIED, INFERRED, VERIFIED-LOG or VERIFIED-SRC.
- The apply runs on the game's main thread at a pump boundary (`s2_fit_tick`); the applet hook only stores an atomic request.
- Log texts are exact: `SIMS2_SWITCH_GFX applied mode=docked source=dock changed=Shadows:2>3,EffectsQuality:2>3 same=8 unknown=0 verify=ok`; a read-back that differs ends `verify=mismatch:Shadows(want 3 got 2)`; nothing changed prints `changed=none`.

## Review Focus
1. Case, spaces and empty values (`graphics = MEDIUM`, `Shadows = Low`, `graphics =`): words match case-insensitively, an empty value is invalid. Task 2, `case_and_empty_values`.
2. Key order in the file (`shadows = high` written before `graphics = low`) must not change the result. Task 2, `key_order_does_not_matter`.
3. The boot request and the first docking event name the same mode: the second one must set nothing. Task 3, `unchanged_values_get_no_set`.
4. The game clamps a value or returns one the table does not list: report the mismatch once, never loop. Task 3, `read_back_mismatch_is_reported_once`.
5. Every INI on a console today has no graphics key: nothing is requested, nothing is logged, `PORT_OPTION_MINIMAL_GRAPHICS` is exported as before. Task 2 `no_graphics_keys_requests_nothing`, Task 4 wiring check.

---

### Task 1: Option table and presets (pure)

**Files:**
- Create: `switch/launcher/gfx_options.{h,c}`, `switch/launcher/gfx_presets.{h,c}`, `switch/tests/gfx_presets_check.c`, `tools/check_switch_graphics_presets.py`
- Modify: `tools/check_switch_host_layer.py` (new probe `gfx_presets`, sources passed as `extra_sources`), `switch/launcher/launcher.mk` (`EXTRA_SOURCES`)

**Interfaces:**
- Produces (`gfx_options.h`): `enum gfx_option { GFX_TEXTURE_DETAIL, GFX_OBJECT_DETAIL, GFX_SHADOWS, GFX_EFFECTS, GFX_LIGHTING, GFX_REFLECTIONS, GFX_SNOW, GFX_OBJECT_HIDING, GFX_UI_OPAQUE, GFX_LIVE_PIP, GFX_LOT_IMPOSTERS, GFX_LOT_OCCUPANTS, GFX_LOT_SKIRT, GFX_ANIMATION_SAMPLING, GFX_OPTION_COUNT }` (the spec table's order); `struct gfx_values { signed char value[GFX_OPTION_COUNT]; }` (-1 = unset); `void gfx_values_clear(struct gfx_values *)`; `bool gfx_values_any(const struct gfx_values *)`; `const char *gfx_option_key(enum gfx_option)`; `const char *gfx_option_manager_name(enum gfx_option)`; `bool gfx_option_find(const char *key, enum gfx_option *out)`; `bool gfx_option_parse(enum gfx_option, const char *word, int *value)` (false outside the option's domain; case-insensitive).
- Produces (`gfx_presets.h`): `enum gfx_preset { GFX_PRESET_HIGH, GFX_PRESET_MEDIUM, GFX_PRESET_LOW, GFX_PRESET_MINIMAL }`; `bool gfx_preset_find(const char *word, enum gfx_preset *out)`; `void gfx_preset_values(enum gfx_preset, struct gfx_values *out)`; `void gfx_resolve(const struct gfx_values *keys, bool has_preset, enum gfx_preset preset, struct gfx_values *out)` (explicit key, else preset slot, else unset).

- [ ] **Step 1: Write `gfx_presets_check.c`** (prints `gfx_presets checks passed`), with these tests and the spec's exact values, slots in the enum order above:
  - `preset_columns`: high `{3,3,3,3,3,1,1,-1,0,-1,1,1,1,2}`, medium `{3,3,2,2,2,1,1,-1,1,-1,1,1,1,2}`, low `{2,2,2,1,1,0,0,-1,1,-1,1,0,1,2}`, minimal `{1,2,1,1,1,0,0,-1,-1,-1,0,0,0,1}`.
  - `option_words`: `texture_detail`, `shadows`, `effects`, `lighting` take low 1, medium 2, high 3; `object_detail` takes medium 2, high 3 and rejects `low`; `reflections`, `snow`, `object_hiding`, `ui_opaque`, `live_pip`, `lot_imposters`, `lot_occupants` take off 0, on 1; `lot_skirt` takes `0` to `3` only (`4`, `-1` rejected); `animation_sampling` takes low 1, medium 2 and rejects `high`; `HIGH` equals `high`; `""` is rejected; `gfx_option_find("SHADOWS")` works, `"shadow"` does not.
  - `manager_names`: `MaterialDetail, ObjectDetail, Shadows, EffectsQuality, LightingQuality, Reflection, SnowOnGround, ObjectHiding, OpaqueUI, LivePIP, EnableLotImpostersInLot, EnableNeighborhoodOccupantsInLot, LotSkirtSizeIncrease, AnimationSamplingLevel`.
  - `resolve`: an explicit key beats the preset in its slot only; `object_hiding` stays unset under every preset; no preset and no key leaves all 14 unset.
- [ ] **Step 2: Write `tools/check_switch_graphics_presets.py`** with `check_minimal_matches_android()`: it reads the `minimal_options[]` array of `android/host/sims2_settings.c` and fails unless it equals the `minimal` column entry for entry by manager name (11 entries; `OpaqueUI` is not in it). Run both: `python3 tools/check_switch_host_layer.py` and `python3 tools/check_switch_graphics_presets.py`. Expected: FAIL (modules missing). Record the line.
- [ ] **Step 3: Implement** the two modules from the signatures; the table is one `static const` array of `{key, manager_name, domain}` rows. Re-run both: PASS.
- [ ] **Step 4: Commit** (`feat(switch): graphics option table and presets, host-tested`).

### Task 2: INI keys per mode

**Files:**
- Create: `switch/launcher/gfx_ini.{h,c}`
- Modify: `switch/launcher/mode_profile.{h,c}`, `switch/launcher/ini_parse.{h,c}`, `switch/launcher/ini_values.c`, `switch/launcher/launcher.mk`, `tools/check_switch_launcher.py` (add the three gfx sources), `switch/tests/launcher.c`

**Interfaces:**
- Consumes: Task 1.
- Produces: `struct mode_profile` gains `struct gfx_values gfx` (all unset by `mode_profile_default`); `struct launcher_config` gains `bool graphics_live` (default true) and `unsigned graphics_flip` (seconds, 0 = off, clamped 0..3600); `struct gfx_ini_mode { struct gfx_values keys; bool has_preset; enum gfx_preset preset; unsigned seen; }`; `enum gfx_ini_result { GFX_INI_NOT_GRAPHICS, GFX_INI_OK, GFX_INI_DUPLICATE, GFX_INI_INVALID }`; `enum gfx_ini_result gfx_ini_assign(struct gfx_ini_mode *, const char *key, const char *value)` (`graphics` or a table key; keys and words case-insensitive); `void gfx_ini_resolve(const struct gfx_ini_mode *, struct gfx_values *out)`.

- [ ] **Step 1: Add tests to `switch/tests/launcher.c`** (RED: the fields and keys do not exist):
  - `graphics_keys_parse_per_mode`: `[handheld]\ngraphics = low\nshadows = high\n[docked]\ngraphics = high\nreflections = off\n` gives handheld = the low column with shadows 3 and docked = the high column with reflections 0, and `report` is all zero.
  - `key_order_does_not_matter`: the same text with `shadows = high` before `graphics = low` gives the same `gfx` values.
  - `no_graphics_keys_requests_nothing`: `launcher_default_ini` and an empty file leave every slot of both modes unset (`gfx_values_any` false) and `graphics_live` true.
  - `explicit_key_does_not_leak`: `[handheld] shadows = low` only: docked stays all unset.
  - `case_and_empty_values`: `Graphics = MEDIUM` and `SHADOWS = Low` work; `graphics =`, `shadows = ultra`, `object_detail = low`, `lot_skirt = 4` each add 1 to `invalid` and change nothing.
  - `duplicates_and_misplaced_keys`: `shadows` twice in one mode (also `Shadows` then `shadows`) adds 1 to `duplicates` and the last valid value wins; `[game] shadows = low` and `[debug] graphics = low` each add 1 to `unknown`.
  - `game_and_debug_keys`: `[game] graphics_live = false` parses, `graphics_live = sometimes` adds 1 to `invalid`; `[debug] graphics_flip = 20` parses, `99999` clamps to 3600 and adds 1 to `clamped`.
  - `every_key_at_once`: all existing keys of both modes, `[game]` and `[debug]`, plus every graphics key and `graphics_live`/`graphics_flip`, in one file: `duplicates == 0`, `unknown == 0`, `invalid == 0`.
- [ ] **Step 2: Run `python3 tools/check_switch_launcher.py`**. Expected: FAIL to compile. Record it.
- [ ] **Step 3: Implement.** `ini_parse.c` keeps one `struct gfx_ini_mode` per mode in its parse state and offers a handheld/docked key to `gfx_ini_assign` before `ini_apply_value`; after the last line it calls `gfx_ini_resolve` into each profile. `graphics_live` and `graphics_flip` need duplicate-detection ids: ids 61 and 62 belong to `[game] audio_cubic`/`cas_layout` on branch `upstream-0-5-1`, so use 63 and 64 by widening the parser's seen set to `uint64_t seen[2]` (keep or update the `_Static_assert`s so they stay true). `launcher_default_ini` gains `graphics_live = true` under `[game]`, `graphics_flip = 0` under `[debug]` and commented examples (`; graphics = medium`) under `[handheld]`/`[docked]`; `tools/check_switch_hardware_kit.py` must still pass.
- [ ] **Step 4: Run `python3 tools/check_switch_launcher.py` and `python3 tools/check_switch_hardware_kit.py`**: PASS.
- [ ] **Step 5: Commit** (`feat(switch): per-mode graphics keys and presets in sims2.ini`).

### Task 3: Request and apply state machine (pure)

**Files:**
- Create: `switch/host/gfx_live.{h,c}`, `switch/tests/gfx_live_check.c`
- Modify: `tools/check_switch_host_layer.py` (probe `gfx_live`; add `gfx_live.c` to `PURE_SOURCES`), `switch/Makefile` (`EXTRA_SOURCES`, beside `host/thread_profile.c`)

**Interfaces:**
- Produces (`gfx_live.h`, no libnx, no launcher headers): `struct gfx_wanted { const char *name; uint32_t value; }`; `struct gfx_request { const char *mode; const char *source; unsigned count; struct gfx_wanted wanted[16]; }` (`mode` is `"handheld"` or `"docked"`, `source` is `"boot"`, `"dock"` or `"flip"`); `struct gfx_port { void *context; bool (*begin)(void *); bool (*get)(void *, const char *name, uint32_t *value); void (*set)(void *, const char *name, uint32_t value); void (*commit)(void *); void (*end)(void *); void (*log)(void *, const char *line); }` (`begin` takes the option manager and scratch memory, false = not available now; `get` false = the manager does not know the name; `commit` is `0xA064C42A` plus the panel refresh); `void gfx_live_init(struct gfx_live *, bool live_changes)`; `void gfx_live_request(struct gfx_live *, const struct gfx_request *)` (replaces a pending one); `void gfx_live_tick(struct gfx_live *, bool game_ready, uint64_t now_ns, const struct gfx_port *)`; `bool gfx_flip_due(uint64_t *last_ns, uint64_t now_ns, unsigned seconds)`.

- [ ] **Step 1: Write `gfx_live_check.c`** (prints `gfx_live checks passed`) with a fake manager (a name to value table, settable clamp rule, a call log) and an injected clock. Tests:
  - `nothing_before_ready`: a request and ticks with `game_ready` false make no `begin`, `get` or `set` call; `ready_never_goes_back`: after one ready tick, a later request applies although `game_ready` is false again.
  - `first_ready_tick_applies`: Shadows 2 with the manager holding 3 logs `SIMS2_SWITCH_GFX applied mode=docked source=boot changed=Shadows:3>2 same=0 unknown=0 verify=ok`, calls `set` once and `commit` once.
  - `request_naming_nothing_logs_nothing` (`count == 0`: no call, no line).
  - `unchanged_values_get_no_set`: every wanted value already held: no `set`, no `commit`, line ends `changed=none`.
  - `unknown_names_are_skipped_and_logged_once`: `get` false for one name: it counts in `unknown=1`, one `SIMS2_SWITCH_GFX unknown option=<name>` line per session, none on the second request.
  - `read_back_mismatch_is_reported_once`: the fake clamps Shadows 3 to 2: the line ends `verify=mismatch:Shadows(want 3 got 2)`, there is no second `set`, and the request is finished.
  - `failing_manager_retries_once_per_second`: `begin` false: ticks at 0, 0.4, 0.9 s make one attempt, a tick at 1.0 s the second; one `SIMS2_SWITCH_GFX waiting reason=manager` line in total; the request survives until `begin` succeeds.
  - `two_requests_before_a_tick_apply_the_last`.
  - `graphics_live_false_applies_boot_and_drops_dock`: `live_changes` false: a `boot` request applies, a `dock` and a `flip` request each log `SIMS2_SWITCH_GFX dropped source=<source> reason=graphics_live=false` and set nothing.
  - `flip_due`: `gfx_flip_due` is false at the first call (it arms the clock), true after `seconds` have passed, false again right after; `seconds == 0` is always false.
- [ ] **Step 2: Run `python3 tools/check_switch_host_layer.py`**. Expected: FAIL (module missing). Record it.
- [ ] **Step 3: Implement `gfx_live.{h,c}`.** The apply order is the spec's: `begin`, `get` for each wanted name, `set` only for the names that differ, one `commit` if anything was set, `get` again for every changed name, `end`, one log line. `end` is called whenever `begin` succeeded.
- [ ] **Step 4: Run `python3 tools/check_switch_host_layer.py`**: PASS. **Commit** (`feat(switch): graphics request state machine, host-tested with a fake manager`).

### Task 4: Switch wiring

**Files:**
- Modify: `switch/launcher/live_profile_libnx.c`, `switch/launcher/apply_settings_libnx.c`, `switch/runtime/switch_hooks.h`, `android/host/sims2_settings.c`, `tools/check_switch_graphics_presets.py`
- Test: the same script (static wiring, RED first)

**Interfaces:**
- Consumes: Tasks 1 to 3.
- Produces: `int switch_take_graphics_profile(struct gfx_request *request)` in `switch_hooks.h` (1 = a request was taken; includes `../host/gfx_live.h`).

- [ ] **Step 1: Extend `tools/check_switch_graphics_presets.py`** with `check_wiring()` (RED): `live_profile_libnx.c` defines `switch_take_graphics_profile`, stores the boot request in `launcher_start_modes` only for a mode whose `gfx` has a slot set (`gfx_values_any`), stores the docking request in the applet hook and does nothing else there; it fills `struct gfx_request` from `gfx_option_manager_name` and the set slots; `apply_settings_libnx.c` exports `PORT_OPTION_MINIMAL_GRAPHICS` as 0 for a mode that names any graphics option and logs one `SIMS2_SWITCH_GFX note=` line when exactly one of the two modes names options; `sims2_settings.c` has, inside `#if VOID_PLATFORM_IS_SWITCH`, a port that calls `option_manager()`, `GetOption` at `MEM32(MEM32(manager) + 56)`, `SetOption` at `+52`, `0xA064C42Au` and the panel refresh `0xA064CB41u` exactly as `apply_minimal_graphics` does, and `s2_fit_tick` calls the Switch step inside the existing Switch branch (above the `#line 410` marker; nothing below it changes); the `[debug] graphics_flip` request alternates modes through `gfx_flip_due`. Run it: FAIL. Record it.
- [ ] **Step 2: Implement.** The step is `switch_apply_graphics_profile()`: take a request if one is pending, `gfx_live_request`, then `gfx_live_tick(&state, ui_fit_chooser || ui_fit_town_loading || ui_fit_option, void_monotonic_ns(), &port)`. The port saves and restores the guest registers around `begin`/`end` (`void_regs_save`/`void_regs_load`), takes a 64-byte guest block (`void_galloc`, name at 0, value at 56, initial `0xFFFFFFFF` means unknown) and frees it in `end`. Forward-declare what the earlier line needs near `apply_minimal_graphics`'s declaration. The game log gets the same `SIMS2_SWITCH_GFX` text as `[settings] graphics ...`.
- [ ] **Step 3: Run the wiring script, `python3 tools/check_switch_m3_identity.py` (SAME) and `python3 tools/check_switch_all.py` for the host-only groups**: PASS. **Commit** (`feat(switch): apply the mode's graphics options live through the game's option manager (EMULATOR-ONLY, device UNVERIFIED)`).

### Task 5: Evidence and docs

**Files:**
- Modify: `docs/sot/switch.md`, `docs/sot/switch-android-parity.md`, `docs/README.md` if a doc is added
- Create: `tmp/sdmc-graphics/` (ignored; the SD folder of the run)

- [ ] **Step 1: Queue** `check_all` (`--arg require_all=true`) and `build_runtime` (`--arg target=link`) for the worktree; both PASS, or read the failure (`python3 tools/tq.py result ID`) and fix it in a new commit.
- [ ] **Step 2: Emulator run (EMULATOR-ONLY).** Ask `claude-5631` for an `sdmc` alias on `tmp/sdmc-graphics/` (a copy of `tmp/sdmc-zip-main/` whose `sims2.ini` has `[handheld] graphics = low`, `[docked] graphics = high`, `[debug] graphics_flip = 20`), then `python3 tools/tq.py submit emulator --worktree <wt> --arg nro=build/switch/m3/sims2_m3.nro --arg sdmc=graphics --arg zip=main --arg marker=SIMS2_SWITCH_BOOT_OK --arg hold_after_marker=120 --arg timeout=600 --arg log=true`. Expected in the launcher and game logs: an `applied` line for the boot request and one per flip, each `verify=ok`, or a plain statement of why not (the game never reached the chooser, the manager never answered). Quote the lines.
- [ ] **Step 3: Docs.** `docs/sot/switch.md` gets the INI keys, the rule (a mode applies exactly the options it names; an option no mode names is never touched), the log lines and the labels; `switch-android-parity.md` gets the row. Run `python3 tools/check_switch_docs.py`: PASS. **Commit.**
- [ ] **Step 4: Report** to `claude-5631`: branch, SHA, job ids with verdicts, the quoted log lines, what is UNVERIFIED (the console, `SetOption` in a lot, the performance effect).
