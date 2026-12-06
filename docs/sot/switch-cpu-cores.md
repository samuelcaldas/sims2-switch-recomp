# Switch CPU cores and threads: requirement and budget

Status: **requirement set by the owner on 2026-12-06; nothing here is measured on the console yet.** Every number marked
`console log` comes from `tmp/switch-hw-logs/hw-run-20261206-1345/sims2-log.txt` (NRO `13d875c`, owner run that reached the
neighbourhood selection screen). The CPU-time columns of the port's own frame logs are not reliable on the console (see
"How to measure"), so no CPU-utilisation claim is made. Hardware claims stay UNVERIFIED until the owner says otherwise
([switch-claims-matrix.md](switch-claims-matrix.md)).

## Requirement

The port must use **all the cores and threads the console gives an application, efficiently**:

1. No core sits idle while there is work for it. Work that does not have to run on the guest thread runs on another thread.
2. No thread waits for the guest thread while running on the guest thread (it waits for itself: see "Rules", rule 1).
3. No oversubscription: the number of runnable host threads stays at or below the number of application cores, except for
   threads that are asleep almost all the time (timers, loggers).
4. Every claim about it is measured, with the measurement named (frame time, per-thread wait, thread inventory). A change
   that adds a thread must say what it takes off the guest thread and how it was measured.

Why: the recompiled guest executes on **one core at a time** (below), so speed on the console comes only from moving
everything else (rendering, audio, file I/O, shader work, input, decoding) off that core and keeping that core fed.

## Hardware facts used by the code

| Fact | Where | Status |
| :--- | :--- | :--- |
| An application gets 3 cores (0, 1, 2) | `APPLICATION_CORES = 3` in `switch/compat/compat_wrappers.c`; `sysconf(_SC_NPROCESSORS_CONF/ONLN)` answers 3 (`switch/compat/include/unistd.h`) | VERIFIED-SRC (the constant); that core 3 belongs to the system is INFERRED |
| `sched_setaffinity` accepts only cores 0 to 2 and forwards the mask to `svcSetThreadCoreMask` **for the calling thread** (the `pid` argument is ignored) | `compat_sched_setaffinity` in `switch/compat/compat_wrappers.c`, `compat_set_core_mask` in `switch/compat/compat_nx.c` | VERIFIED-SRC |
| The cores are homogeneous (Cortex-A57); there is no `cpu_capacity` or `cpuinfo_max_freq` under sysfs, so the big-core logic leaves the scheduler alone | `big_cores_init` in `android/host/threads.c` ("homogeneous or unknown: leave the scheduler alone") | VERIFIED-SRC; no `[void] the main guest thread runs on cpus` line in the console log |
| The game thread is created with priority `0x2C` and core `-2` (the process default, any allowed core) | `GAME_THREAD_PRIORITY`, `GAME_THREAD_CORE` in `switch/m3/src/main.c` | VERIFIED-SRC |
| The render thread is **not** pinned on Switch (`leave_game_cores` is compiled out) | `d3d_rt_apply_cores` in `android/host/d3d9_thread.c` (`#if !VOID_PLATFORM_IS_SWITCH`); the console log has `[rt] render thread started` and no `[rt] render thread on N cores` line | VERIFIED-SRC and console log |

## The guest runs on one core at a time

`android/host/threads.c` (header comment): one host pthread per guest thread; **only the thread holding the machine runs
lifted code or touches the global register file**; a host call that blocks releases the machine; lifted loops hand it over
periodically; the lock is a FIFO ticket lock. The console log shows the hand-offs (`[machine] last 10 s: 7681 handoffs,
over 1 ms 2034, over 4 ms 141, over 10 ms 44, slowest 12.0 ms`). So the guest's own CPU work cannot spread over three
cores without changing that design; making the guest itself parallel is **not** part of this requirement and is not
planned (it would break the register-file model).

## Thread inventory (Switch build)

| Thread | Purpose | Created at | Placement today |
| :--- | :--- | :--- | :--- |
| libnx main thread | boot, applet polling, `[heartbeat]` | `switch/m3/src/main.c` (`run_heartbeat`) | scheduler decides |
| Game thread (guest main thread) | runs lifted code, the Win32 message loop, `Present` | `start_game_thread` (`threadCreate`) | priority `0x2C`, core `-2` |
| Other guest threads | one host pthread per `CreateThread` (including the game's own SND service thread, which is guest code) | `android/host/threads.c` | scheduler decides; share the machine lock |
| Render thread | executes the recorded D3D9 command ring with OpenGL ES (32 MB ring) | `android/host/d3d9_thread.c` | not pinned |
| Block-cache flusher | writes dirty 32 KB blocks back to the SD card (E10) | `android/host/readcache.c` | all three cores |
| Input pump | samples HID (touch, pad, mouse, keyboard) and runs the recogniser off the game thread | `switch/host/input_pump.c` (branch `input-thread`, not merged when this was written) | scheduler decides; 512 KiB stack, 8 ms period |
| GL program linkers (`[debug] async_link`, **off by default**) | link GL programs in the background (E4) | `android/render/s2r_gles.c` | scheduler decides; shared contexts do not share objects in the emulator, console UNVERIFIED |
| Small helpers | `[iostat]` reporter, registry store writer, multimedia timers, GPU timer watcher, audio log worker, script replay | `android/host/*.c` | asleep almost always |

Audio output is a guest SND service thread plus the `audout` sink (`switch/audio/audout_sink.c`); where its mixing runs is
set by the guest, not by a host thread of its own.

## What the console log says (selection screen, NRO `13d875c`)

- `[gl] frame 13574: 27.2 fps; per frame 36.8 ms wall ... 36.8 ms render (28.7 ms waited, 0.0 syncs), 0.0 ms machine wait,
  51 draws`. By the code (`game_wait` in `android/host/d3d9_thread.c`), `waited` is the time **the game thread waits for the
  render thread**: about 78% of each frame at that screen. Reading: on the selection screen the render side, not the
  guest, limits the frame time. Why the render side is slow (OpenGL ES driver cost per draw, GPU, upload path) is not
  measured. The emulator profile (E5, [emulator-errors-todo.md](emulator-errors-todo.md)) showed the opposite split
  (GL 0.6-3.5% of slow frames, the guest dominates), so the two environments must not be mixed.
- The same line prints `36.8 ms cpu` and `36.8 ms render`, equal to the wall time, so the thread CPU clock reads wall time
  on the console (UNVERIFIED cause). Do not use those columns as CPU utilisation.
- Start-up is guest and file work, not render work: the same log has a 21.3 s frame (`[s2r-gl-time] frame 21288.5 ms`, GL
  about 113 ms of it) and a 291.1 s frame (`frame 291119.0 ms`, GL about 41 ms), and `[loading] startup screen 410.4 s: 414
  frames`. In that log 51 two-second `[iostat]` periods spend 97.6 s inside the game's file copies (`copy`; counted on the
  per-period part of each line, not the cumulative `all` part): the game copied files again on this start (what it copies is not logged)
  although the earlier run had already populated `userdata/`. About 190 s of the 291 s frame is not attributed yet. During start-up two of
  the three cores have nothing to do.

## Rules for new code

1. **Never block on the guest thread for an answer only the guest thread can give.** The touch recogniser asks the game
   what is under a finger and waits for the guest thread to dispatch a marker message; run inside `d3d_present` it waited
   for itself until its 500 ms timeout (`[touch-query] zero ... ms=500 done=0`, 16 times in the console log). Anything that
   calls `s2_touch_*` pick functions runs on its own thread, like the Java UI thread on Android.
2. A thread has a name where the platform allows it, an explicit stack size, a stop flag and a join (`input_pump.c` is the
   pattern); no detached thread without a reason in a comment.
3. Core placement is set from inside the thread (`sched_setaffinity` applies to the caller on Switch) and only after a
   measured gain; the default is the scheduler. Never pin two busy threads to the same core.
4. Bounded work per wake-up; no spinning loops beyond the existing short spin in `game_wait`.
5. A new thread is documented here (inventory row) in the same commit.

## Candidate work (not started, none measured on the console)

| Idea | What it would move off the guest thread | Evidence needed first |
| :--- | :--- | :--- |
| Pin or hint the render thread to its own core on Switch | scheduling noise between render and guest | a console run with per-frame `waited` and frame time with and without the hint |
| Background GL program linking (`[debug] async_link = true`) | shader link stalls | console check that a linker context shares objects (the emulator does not, E4) |
| Reduce render-side cost per draw (state caching, batching, driver threading in the GL stack if the build has it) | the 78% wait at the selection screen | where the render thread spends its time (needs a reliable per-thread clock) |
| Overlap the start-up file work (user-data copy, ZIP reads, texture decode) with the guest on a helper thread | the ~98 s of `copy` and the other start-up file work inside the 291 s frame (410 s start-up screen) | `[iostat]` per-phase times from a console run after E10; whether the copy must be sequential for the game's logic |
| A per-thread CPU clock that works on the console | nothing by itself; enables every other measurement | a small probe NRO or `[debug]` option; INFERRED that `svcGetInfo` thread tick counts can serve, UNVERIFIED |

## How to measure (existing log lines)

`[gl] frame N` (fps, per-frame wall, `waited`), `[s2r-frame]` and `[s2r-gl-time]` (slow frames, `[debug] frame_profile =
true`), `[iostat]` (main-thread time per category every 2 s, including `wcache`), `[machine]` (guest hand-offs per 10 s),
`SIMS2_SWITCH_INPUT ...` (input thread, file log). Collect them with the hardware kit flow in
[switch-hardware-gate.md](switch-hardware-gate.md); the owner's run is the verdict.
