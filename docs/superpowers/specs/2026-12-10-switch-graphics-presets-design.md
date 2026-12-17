# Switch graphics presets per mode, with per-option control, applied live — design

Status: **APPROVED by the owner on 2026-12-11** ("aprovado a spec graphics-presets"), as drafted on 2026-12-10, with no change
requested. The owner did not answer open point 1 separately, so the preset tables stay exactly as proposed and `medium` stays
INFERRED from the four differences in the owner's file; the first console run is where the owner corrects the values (they are
one table in code). Nothing is built yet (2026-12-11); the plan is `docs/superpowers/plans/2026-12-11-switch-graphics-presets.md`.
The owner asked, in three messages on
2026-12-10: "conseguimos definir presset das configs do jogo? ja configurei o jogo no meu console para usar graficos baixos e
acho que o desempenho melhorou. podemos inspirar nessa config para definir um preset para switch?"; then "podemos ter preset
para docker e handheld? podemos ter controle granular? na tela de config grafica do jogo temos varias opçoes que poderiam
existir no ini tambem"; then, answering the builder's question about docking, "as configs devem mudar ao vivo". Every
statement about what the console does is **UNVERIFIED** until the owner reports; no performance claim is made (the owner's
"acho que o desempenho melhorou" is OWNER-REPORTED and no log pair compares two comparable scenes).

## Intent
The owner lowered some of the game's graphics options on the console and feels the game runs better. The port has one switch
for this today (`minimal_graphics`, an Android preset that was never run on the console), and one set of options for both ways
of playing. The owner wants to describe, in `sims2.ini`, which graphics options each mode uses: a preset per mode (Handheld,
Docked), any single option on its own, and the change happening when the console is docked or undocked, without restarting.

## What exists today
All facts below are VERIFIED-SRC unless a label says otherwise.
* **The game's option list** is `EP9/TSData/Res/Config/Graphics Rules.sgr` (read from the owner's zip, never committed). Each
  option has levels (`Low` 1, `Medium` 2, `High` 3; `Off` 0, `On` 1; `LotSkirtSizeIncrease` 0 to 3). Every start the script sets
  every option to its default (below); the panel's choices are saved in `Config/userProps.xml` as `option*` keys, and the game
  applies them after the script (INFERRED order; Android's preset relies on it too).
* **Android's Minimal Graphics** (`android/host/sims2_settings.c`, `apply_minimal_graphics`) sets 11 options through the game's own
  option manager: a guest call to `GetOption(name,&value)` (vtable +56), `SetOption(name,value)` (vtable +52), then `0xA064C42A`
  ("what the panel does after each of its buttons") and a refresh of the panel when it is open. It keeps the previous values in
  `port-graphics-before-minimal.txt` so that Off restores them. It runs from `s2_fit_tick` (the message pump of the game's main
  thread, `user32.c:535/539`) only while the chooser, the town loading screen or the options window is up, because "loading
  userProps.xml also queues changes; GetOption cannot run before the game's configuration is ready" (source comment). Its source
  also says that textures, lot skirt, occupants and the like "change at the next lot or town load".
* **That file is built for the Switch** (`switch/m3_compile_sweep.json`: `sims2_settings.c` passes) and `s2_fit_tick` already
  carries a Switch-only step, `switch_apply_display_profile`, fed by `switch_take_display_profile` (`live_profile_libnx.c`): an
  applet hook (`AppletHookType_OnOperationMode`) stores the new mode and the next tick applies that mode's UI scale, frame cap and
  render scale. Graphics options are not part of it.
* **The launcher INI** (`switch/launcher`) has `[game]`, `[handheld]`, `[docked]`, `[debug]`; `struct mode_profile` holds the per
  mode values; `launcher_apply_initial_settings` exports them as `S2_*` and `PORT_OPTION_*` before the guest boots, choosing the
  profile by `appletGetOperationMode()`. The INI parser keeps a 64-bit "seen" set to report duplicate keys (`PROFILE_ID_OFFSET` 13 ids for the shared keys, then 24 per
  mode), which has no room for 15 more keys per mode.
* **The owner's file** (`userProps.xml` pulled from the console SD on 2026-12-10; MTP gives no modification time, so when the game
  last saved it is unknown) holds `optionMaterialDetail 3`, `optionObjectDetail 3`, `optionShadows 2`, `optionEffectsQuality 2`,
  `optionLightingQuality 2`, `optionOpaqueUI 1`, `optionReflection 1`, `optionSnowOnGround 1`, `optionObjectHiding 0`,
  `optionEnableLotImpostersInLot 1`, `optionEnableNeighborhoodOccupantsInLot 1`, `optionLotSkirtSizeIncrease 1`. Against the
  defaults of the table below exactly four differ: **Shadows Medium, Effects Medium, Lighting Medium, UI opaque**. All four are in
  the cheaper direction, and UI opacity is something nobody changes by accident, so INFERRED: these four are what the owner calls
  "gráficos baixos". The shadow state `sim=0 objects=0 guob=1 heightMap=1` in an older console log is Shadows Medium too.

| INI key | Game option (manager name) | Panel label | Values (INI word = value) | EP9 default | Takes effect |
|---|---|---|---|---|---|
| `texture_detail` | `MaterialDetail` | Texture Detail | low 1, medium 2, high 3 (low: no bump mapping, textures 2 mip levels down; medium: 1 down) | high | next lot or town load (INFERRED) |
| `object_detail` | `ObjectDetail` | Sim/Object Detail | medium 2 (LODs, fewer bone weights), high 3; the game has no low | high | next lot (INFERRED) |
| `shadows` | `Shadows` | Shadows | low 1 (none), medium 2 (ground and height-map only), high 3 (also Sims and objects) | high | at once (INFERRED) |
| `effects` | `EffectsQuality` | Graphic Effects | low 1 (2000 particles), medium 2 (5000), high 3 (10000) | high | at once (INFERRED) |
| `lighting` | `LightingQuality` | Lighting | low 1, medium 2 (adds portal lighting, specular), high 3 (adds wall and floor normal maps) | high | at once (INFERRED) |
| `reflections` | `Reflection` | Reflections | off 0, on 1 | on | at once (INFERRED) |
| `snow` | `SnowOnGround` | Snow on Ground | off 0, on 1 | on | at once (INFERRED) |
| `object_hiding` | `ObjectHiding` | Object Hiding | off 0, on 1 | off | at once (INFERRED) |
| `ui_opaque` | `OpaqueUI` | UI Transparency | off 0, on 1 (on = opaque) | off | at once (INFERRED) |
| `live_pip` | `LivePIP` | Picture in Picture | off 0, on 1; mapping to the panel check box **UNVERIFIED** (the rules script's `$Off` block sets `livePIP true`) | on | UNKNOWN |
| `lot_imposters` | `EnableLotImpostersInLot` | none | off 0, on 1 | on | next lot (INFERRED) |
| `lot_occupants` | `EnableNeighborhoodOccupantsInLot` | none | off 0, on 1 | on | next lot (INFERRED) |
| `lot_skirt` | `LotSkirtSizeIncrease` | none | 0 to 3 (5, 9, 18, 36 tiles) | 1 | next lot (INFERRED) |
| `animation_sampling` | `AnimationSamplingLevel` | none | low 1 (nearest frame), medium 2 (two frames and slerp); the game has no high | medium | at once (INFERRED) |

Left out of v1 on purpose: `showXRayCursor` (a plain `userProps.xml` flag, not an option of the rules script, so it has no
manager path), `Ceiling`, `SubjectTracking`, `SpecialEventCamera`, `SimulatorControls` (visiting Sims 8/6/2), `SoundQuality` and the
screen options (`ScreenModeResolution`, `DirtyRect`, `Turbo`, `FullscreenFadeEffect`; resolution, render scale and the upscaler
already have their own keys).

## Goals
* A preset per mode: `graphics = high | medium | low | minimal` in `[handheld]` and in `[docked]`.
* One INI key per option of the table, in each mode, overriding the preset.
* The options of the active mode are applied when the game's configuration is ready after the start, and again whenever the
  console is docked or undocked, while the game runs.
* Honest evidence: every apply is logged with the values before and after and a read-back of what the game now holds.

## Non-goals
* No on-screen menu, no profile per save game, no change to the game's own options panel.
* No change to resolution, render scale, upscaler, frame cap, UI scale or clocks (they keep their keys and their live path).
* The options left out above; audio options; Android behaviour.
* No claim that a preset is faster. The owner measures; the emulator cannot.

## Anti-goals (a failure even if it "works")
* A preset that silently rewrites options the mode never named (the owner's panel choices must survive).
* A live apply that can crash the game with no way back: it ships with a switch (`graphics_live = false`).
* Two mechanisms that disagree about the same option (`minimal_graphics` and `graphics = minimal` both on).
* A change in the Android build: `tools/check_switch_m3_identity.py` stays SAME.

## Constraints
* Switch-only additions to `android/**` sit under `#if VOID_PLATFORM_IS_SWITCH` and keep the desktop preprocessing identical
  (the identity check preprocesses with the Switch flag off; the existing `#line 325` trick keeps diagnostic line numbers).
* The repository rules: functions of 15 lines or fewer, modules under 200 lines (`ini_parse.c` has 147 and `ini_values.c` 168, so the
  graphics keys go in new modules), `-Werror`, TDD with the RED run recorded, slow jobs through `python3 tools/tq.py`, new tracked
  paths allowed by the publication allowlist, `docs/sot/switch.md` and `docs/sot/switch-android-parity.md` updated, no keys, game
  data or `.nro` committed.
* The apply runs on the game's main thread at a pump boundary (the thread of the game's own panel); the applet hook only stores
  an atomic request.

## Approaches
**A. Rewrite `userProps.xml` before the guest boots.** The host already does this for the UI scale (`s2_settings_init`), and the
rewrite is pure and easy to test. Trade-offs: boot only, so docking changes nothing; the game then saves the lowered values
at exit and the panel's choices are gone. It does not meet "ao vivo". Rejected.

**B. One live path through the game's option manager, for the start and for every mode change.** The same guest calls as
Android's preset, driven by the mode profile. Trade-offs: one mechanism, matches an existing and shipped precedent, supports
docking; but a `SetOption` in the middle of a lot is not verified anywhere (Android applies only at the chooser, loading or panel),
and a few options only change at the next lot load. **Recommended and chosen by the builder** (the owner decided "live"; the rest is
the builder's call).

**C. B plus a `userProps.xml` rewrite before boot, so the first lot already loads with the preset.** Trade-offs: two mechanisms to
keep equal. Not needed: the ready check below is passed at the chooser or the town loading screen, before a lot loads, so the textures of the
first lot load already follow the preset (INFERRED order). Rejected for v1.

## Design (approach B)
### INI
```ini
[game]
graphics_live = true      ; false: apply once after the start only (the safety switch)

[handheld]
graphics = medium         ; high | medium | low | minimal; leave it out to keep the game's own options
shadows = low             ; any key of the table overrides the preset, in this mode only
reflections = off

[docked]
graphics = high
```
* Values are the words of the table (`low|medium|high`, `off|on`) or, for `lot_skirt`, 0 to 3. A value outside the option's domain
  (`object_detail = low`), an unknown word or a duplicate key is counted by the existing INI diagnostics (`invalid`, `unknown`,
  `duplicates`, which the launcher already logs) and the key is ignored (a duplicate follows the existing rule: counted, and the last valid value wins);
  the rest of the file still counts. The graphics keys and their words are matched case-insensitively (the existing keys are case-sensitive and stay so).
* **Presets** are tables in code (my proposal, the owner decides at review). `high` is the game's EP9 defaults for the 12 options of
  the preset set (texture, object detail, shadows, effects, lighting, reflections, snow, ui_opaque, lot_imposters, lot_occupants,
  lot_skirt, animation_sampling). `medium` is the owner's file (shadows, effects, lighting medium; ui_opaque on; the rest as high).
  `low` goes one step further. `minimal` is exactly Android's `minimal_options[]` (plus nothing).

| option | high | medium | low | minimal |
|---|---|---|---|---|
| texture_detail | 3 | 3 | 2 | 1 |
| object_detail | 3 | 3 | 2 | 2 |
| shadows | 3 | 2 | 2 | 1 |
| effects | 3 | 2 | 1 | 1 |
| lighting | 3 | 2 | 1 | 1 |
| reflections | 1 | 1 | 0 | 0 |
| snow | 1 | 1 | 0 | 0 |
| ui_opaque | 0 | 1 | 1 | (not named) |
| lot_imposters | 1 | 1 | 1 | 0 |
| lot_occupants | 1 | 1 | 0 | 0 |
| lot_skirt | 1 | 1 | 1 | 0 |
| animation_sampling | 2 | 2 | 2 | 1 |

  `object_hiding` and `live_pip` are in no preset (granular only), so a preset never moves them.
* A key resolves as: the mode's explicit key, else the mode's preset value, else **unset**. Unset options are never touched.

### What a mode does to the game (the rule the owner asked about)
**A mode applies exactly the options it names, and nothing else; an option no mode names is never touched.** So a mode without any
graphics key leaves the options as they are, including the values the previous mode set: with only `[handheld] graphics = low`,
docking keeps the low values. To go back, name the option or the preset in the other mode (`[docked] graphics = high`). The
launcher logs one `SIMS2_SWITCH_GFX note=` line when exactly one of the two modes names graphics options (the INI diagnostics are
counters, so this is a log line). Options the game's panel changed and
the INI does not name stay as the player left them. Options the INI names are set again at every start and every mode change, so
the INI wins over the panel for them; the panel's change lasts until the next mode change.

I did not choose Android's snapshot and restore: it needs a persisted baseline (`port-graphics-before-minimal.txt`) that goes stale
when the player also uses the panel, and it makes the result depend on an earlier session.

### When it runs (the ready check and the flow)
1. `launcher_start_modes` marks the boot mode (`appletGetOperationMode()`, as `launcher_apply_initial_settings` does) as the
   pending graphics request. The applet hook stores the new mode as the pending request at each docking change (a later change
   replaces an earlier one that was not applied yet).
2. `s2_fit_tick` (Switch step, next to `switch_apply_display_profile`) takes the request. The game counts as **ready** from the first
   tick on which the chooser, the town loading screen or the options window is up (the flags Android uses); ready never goes back
   to not ready. Before that the request waits. After that it is applied at the next tick, also in a lot (the game's panel calls
   `SetOption` from the same thread; whether that is safe in a lot is UNVERIFIED, which is what `graphics_live` is for).
3. Apply: `option_manager()`; for each named option `GetOption`; the names the manager does not know (`0xFFFFFFFF`) are skipped
   with one log line for the session; values equal to the current ones are skipped; the others get `SetOption`; if anything was
   set, one `0xA064C42A`, and the panel refresh when the panel is open; then every changed option is read back.
4. If no manager can be had, or the guest state is not usable, the request stays and is retried at most once per second, with
   one log line, not one per try.
5. `graphics_live = false`: only the boot request is applied; docking requests are dropped with one log line.

### Log (the evidence the owner and the next session read)
`SIMS2_SWITCH_GFX applied mode=docked source=dock changed=Shadows:2>3,EffectsQuality:2>3 same=8 unknown=0 verify=ok` and, for
a read-back that differs, `verify=mismatch:Shadows(want 3 got 2)`. The same text goes to the game log as `[settings] graphics ...`.

### Code layout (the builder may move lines, not the rules)
* `switch/launcher/gfx_options.{h,c}`: the table above (id, INI key, manager name, domain, words). `gfx_presets.{h,c}`: the preset
  table and `gfx_resolve`. `gfx_ini.{h,c}`: reads the graphics keys of a mode with its own duplicate set, called by `ini_parse` for
  keys it does not know; `launcher_default_ini` gets commented examples.
* **Duplicate-detection ids.** The parser's 64-bit "seen" set has exactly three free ids, 61 to 63 (`PROFILE_ID_OFFSET` 13 + 2 modes
  x stride 24 = 61). Branch `upstream-0-5-1` (upstream 0.5.1-dev, not merged into `main` yet) takes 61 and 62 for `[game] audio_cubic` and
  `cas_layout`, so `graphics_live` takes 63 and every other new key (`graphics_flip`, the per-mode graphics keys) is counted by
  `gfx_ini`'s own set or by widening the set; use named constants, not literals, and keep the existing `_Static_assert`s true.
* `struct mode_profile` gains one `struct gfx_values` (a signed byte per option, -1 unset). `struct launcher_config` gains
  `graphics_live`. A `minimal_graphics = 1` key stays as it is (Android's preset with its snapshot); a mode that also has
  `graphics` ignores it (`PORT_OPTION_MINIMAL_GRAPHICS` is exported as 0) and the diagnostics say so.
* `switch/launcher/gfx_live.{h,c}` (pure): the request state (pending mode, ready latch, retry clock) as a small state machine
  with injected clock and a port of three calls (`get_option`, `set_option`, `commit`). `live_profile_libnx.c` holds the atomic
  and exposes `switch_take_graphics_profile`. The real port is a Switch-only function in `sims2_settings.c`.
* `[debug] graphics_flip = N` makes the pending request alternate Handheld and Docked every N seconds, so an emulator run exercises
  the live path (the emulator cannot dock). It is a test hook and changes nothing when absent.

## Acceptance criteria
1. INI: every key of the table parses in `[handheld]` and `[docked]` into the right slot; a preset fills the 12 slots of its column;
   an explicit key beats the preset in its own mode and does not leak into the other mode; no key leaves every slot unset;
   invalid word, out-of-domain value, duplicate key and a graphics key outside a mode section each raise the matching INI
   diagnostic counter, the way misplaced and duplicate keys do today, and are ignored; `graphics_live` defaults to true.
2. The four preset columns equal the table above (the test holds the expected values), and `minimal` equals Android's
   `minimal_options[]` entry for entry (a check reads that array from `android/host/sims2_settings.c`).
3. `gfx_live`, with a fake manager: nothing happens before ready; the pending request is applied at the first tick after ready;
   a request that names no option does nothing and logs nothing; unchanged values get no `SetOption`; unknown names are skipped and logged once; a commit follows only when something was set;
   a read-back mismatch is reported; a failing manager is retried at most once per second and logged once; two mode changes
   before a tick apply only the last; `graphics_live = false` applies the boot request and drops the docking ones.
4. Switch wiring: `s2_fit_tick` calls the Switch step; the applet hook feeds `switch_take_graphics_profile`; the real port uses
   the manager calls and the vtable offsets above; guards keep the desktop preprocessing identical (identity check SAME).
5. Emulator (EMULATOR-ONLY, owner's zip, `[handheld] graphics = low`, `[docked] graphics = high`, `[debug] graphics_flip = 20`):
   the log shows `applied` lines for the boot request and for flips, each with `verify=ok`, or states plainly why not.
6. Docs: `docs/sot/switch.md` (INI keys, the rule above, the log, the labels) and `docs/sot/switch-android-parity.md`.

## Edge cases the tests cover
Both modes without keys; only one mode with keys (the note); a preset plus a key for the same option in both modes; a flip
during the retry wait; a flip before ready (only the last counts); the same mode twice; the manager appearing only after a few
ticks; every option unknown; a value the game clamps (read-back mismatch); `graphics` with `minimal_graphics`; a missing
or empty INI; a very long value; keys differing only in case.

## Risks and what is not known
* `SetOption` in a lot is the main risk (UNVERIFIED): a crash there is what `graphics_live = false` is for, and the first console run
  should dock and undock in a lot while the log is watched. If it crashes, the fallback is to apply only at the chooser, loading
  and the options panel (Android's gate), which makes a dock change in a lot wait for the next one.
* Whether each option changes the picture at once or only at the next load is INFERRED from Android's comment; the table says so.
* `live_pip` may not be the panel's Picture in Picture; the read-back proves the manager took the value, not what it did.
* The preset values are proposals. Only `medium` rests on the owner's file, and only as INFERRED from the four differences.
* The performance effect is not measured. A fair comparison needs the same scene in two runs.

## Open points for the owner
1. Are Shadows, Effects and Lighting at Medium plus the opaque UI what you mean by "gráficos baixos"? That decides what `medium`
   holds and whether `low` should exist as I defined it; the tables are cheap to change at review. **Not answered separately**
   (2026-12-11): the tables stay as proposed; the owner corrects them after the first console run.
2. Approve this design, or say what to change. Nothing is built before that. **Approved 2026-12-11, no change.**

## Builder's calls (mine, for the owner to correct)
* Words in the INI (`low`, `medium`, `high`, `off`, `on`) instead of the game's numbers.
* `graphics_live` lives in `[game]`; a `[debug]` key does the dock simulation.
* A mode applies only what it names (no snapshot, no baseline); one diagnostic when only one mode names options.
* `showXRayCursor`, `Ceiling`, `SubjectTracking`, `SpecialEventCamera`, `SimulatorControls` and sound are out of v1.
* `minimal` is Android's set unchanged; `low` is my in-between.
* One retry per second when the manager is missing.
