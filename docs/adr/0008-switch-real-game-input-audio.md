# ADR 0008: Switch real-game input and audio integration

Date: 2026-12-04
Status: spike integration; not playable. Emulator rows are EMULATOR-ONLY.

## Decision

The M3 game calls `switch_game_input_frame()` once from `d3d_present()` on the
guest game thread, before the present is queued to the render thread. This keeps
HID reads, `input_session_update()`, and the JNI-equivalent runtime calls on one
documented owner thread. `[handheld] touch` controls touch delivery and each
mode's `[docked] pointer_accel` / `[handheld] pointer_accel` value feeds the
session's acceleration setting. Other touch and pad controls use the existing
`preferences_defaults()` values.

When `[debug] input_script = true`, the same frame path replays consecutive
snapshots from `sdmc:/switch/sims2/input.txt`. It stops replay at EOF, reports
the end, and continues with live HID. The optional `text=...` line is ignored by
the game frame parser and consumed by the keyboard probe to make its headless
run deterministic.

The Switch audio replacement records the first 16 `void_audio_*` host calls in
`SIMS2_SWITCH_AUDIO_CALL` lines. `open` reports the game's requested rate
interval and the selected 48 kHz stereo signed-16 format; `region` records the
guest buffer address, requested frames and reserved frames; `commit`, `wait`,
`want`, `pending_ms` and lifecycle calls record their arguments. The runtime
reports the first successful audout submission or the null-sink fallback frame
count. These counters establish runtime delivery only; they do not establish
audible output.

The INI marker reports `source=file|defaults`, `read` as the file-system read
result, `content` as the parser result or `not-read`, `defaults_written` as the
missing-file defaults write outcome, and `write` as its status or
`not-attempted`. This separates a failed/missing read from successful parsing
and from the later defaults write.

## Evidence

Host checks are recorded as RED/GREEN in the task report. The real-game NRO gate
requires three identical Ryujinx runs, each with `SIMS2_SWITCH_FIRST_PRESENT`
and at least one `SIMS2_SWITCH_INPUT_EVENT n=<count>` marker. The game fixture is
private and mounted read-only; no game data or keys are committed.

| Gate | Result |
| --- | --- |
| Real M3 first present plus scripted input marker, three runs | NOT RUN |
| Real game audio calls and backend frame counter | NOT RUN |
| Scripted keyboard probe completion | NOT RUN |
| swkbd applet completion in headless Ryujinx | UNVERIFIED; prior probe timed out |
| Audible output, latency, hardware behaviour | UNVERIFIED |

## Limits

This remains a Switch spike, not playable. The three emulator runs, if completed,
are EMULATOR-ONLY. The event marker counts mutating `s2_touch_*` calls made by
the input bridge and is capped at eight lines per process. Optional `bridge_ui`
callbacks for native menus and text are not connected by this integration.
