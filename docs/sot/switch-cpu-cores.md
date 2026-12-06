# Switch CPU cores and threads (requirement)

**Status:** requirement recorded 2026-12-06 (owner). R1 (the measurement log) is implemented and host-tested; nothing
here has been measured on hardware yet: the measurement plan below is **NOT RUN**. Labels: VERIFIED-SRC (read in the source of this repo or of the pinned libnx),
CONSOLE-LOG (read in a console run log, not gameplay evidence), INFERRED, UNVERIFIED.

## Requirement

The port must use **all the cores and threads the console gives an application, efficiently**. In practice:

1. Work that does not need the guest machine runs off the guest game thread, on the cores the application may use.
2. No core sits idle while a frame is late, and no thread spins: idle threads sleep on a condition or a timed wait.
3. Every thread has a documented reason to exist, a priority and a core policy, and the console shows where it runs
   and how much CPU it uses (R1 below). A claim that the port "uses the cores well" needs that console evidence; the
   emulator cannot give it (E5: its thread CPU clocks are unreliable and it translates guest code on the same cores).

This is a performance requirement, not a correctness one. It never justifies a change that risks the IPC buffer
guard, audio timing or save integrity; those win.

## What the port assumes about the cores

- Applications get **three cores (0 to 2)**: `APPLICATION_CORES = 3` in `switch/compat/compat_wrappers.c`
  (VERIFIED-SRC). `sched_getaffinity` reports exactly those three; `sched_setaffinity` refuses a mask that names core 3
  (`EINVAL`) and otherwise calls `svcSetThreadCoreMask` **for the calling thread only** (the `pid` argument is ignored), with the current preferred core kept
  (`switch/compat/compat_nx.c`). Core 3 stays unused (it is the system's). Whether core 3 could ever be used by a title
  takeover is UNVERIFIED and not a goal.
- libnx's `pthread_create` makes threads with priority `0x3B` and core `-2` ("the default core for the current
  process"), and then immediately calls `svcSetThreadCoreMask(handle, -1, process_core_mask)`: the **ideal core is
  "none" and the affinity mask is the whole process mask (cores 0 to 2)**, so pthread threads are not pinned to a
  core (`reference/libnx/nx/source/runtime/newlib.c:190-215`; VERIFIED-SRC). The priority is fixed at `0x3B` for every
  pthread thread (no attribute changes it). The game thread is created with priority `0x2C` and core `-2`
  (`switch/m3/src/main.c`, 64 MiB stack). A lower number is a higher priority, so the game thread outranks every helper.
  Whether Horizon then keeps each thread on one core or migrates it is **UNVERIFIED**; R1 answers it.
- The Android big.LITTLE logic does nothing here. `d3d_rt_apply_cores` is compiled out on Switch
  (`#if !VOID_PLATFORM_IS_SWITCH` in `android/host/d3d9_thread.c`; the console log has no `[rt] render thread on ...
  cores` line), and `pin_guest_thread` (`android/host/threads.c`) leaves the scheduler alone when it finds no CPU
  capacity data (INFERRED for the console: it reads `/sys/devices/system/cpu`). The cores are hardware ARM Cortex-A57 (the Makefile tunes for it;
  INFERRED for the console), homogeneous: there is no `cpu_capacity` or `cpuinfo_max_freq` under sysfs.

## The constraint that shapes everything: one guest thread owns the machine

The lifted x86 code runs on global registers; **one guest thread owns the machine at a time**
(`void_machine_enter/leave`, `android/host/host.h`). Guest code therefore does not run in parallel with itself,
whatever the number of guest threads. Parallelism has to come from host work around the machine: rendering, audio
mixing, file I/O, program linking, texture work, input. The `[machine]` line counts the hand-offs: on the
neighbourhood screen 3 486 to 3 621 per 10 s, 270 to 301 of them over 10 ms, slowest 12.1 ms (CONSOLE-LOG,
hw-run-20261206-1345); while the first-run files were written 7 400 to 8 300 per 10 s (hw-run-20261206-125022).

**Rule (from E11):** a host thread must never wait for the guest machine from the guest thread that has to serve it. The
input recogniser did exactly that inside `d3d_present` and every touch query waited its full 500 ms. New helper threads
call the runtime the way the Android Java UI thread does, never from the guest thread.

## Threads today (VERIFIED-SRC; core and priority are the libnx defaults unless stated)

| Thread | Where | Purpose | Notes |
|---|---|---|---|
| libnx main | `switch/m3/src/main.c` | Boot, then the heartbeat loop | idle most of the time |
| Game (guest main) | `switch/m3/src/main.c` `start_game_thread` | Runs the lifted game | prio `0x2C`, core `-2`; the one that owns the machine (the render thread limits the frame on the neighbourhood screen) |
| Other guest threads | `android/host/threads.c` `thread_main` | Game `CreateThread` threads | serialised by the machine lock |
| Render | `android/host/d3d9_thread.c` `render_main` | GL/D3D9 command ring (32 MB), present | no core policy on Switch |
| Audio mix | `android/host/sims2_audio.c`, `audio.c` | The game's SND service thread mixes when the output asks and takes the machine as "urgent" | timing-critical |
| Block-cache flusher | `android/host/readcache.c` | Write-back of dirty file blocks | started on the first cached write; E10 |
| GL program linkers | `android/render/s2r_gles.c` | Background `glLinkProgram` | **off** on Switch (`[debug] async_link = false`, E4) |
| GPU timer watcher | `android/render/s2r_gles.c` `gpusync_watch` | Diagnostic | |
| Diagnostics and helpers | `iostat.c`, `registry.c`, `system.c` (multimedia timers), `android_main.c` (pause flush) | Logging, registry store, timers | |
| Input pump | `switch/host/input_pump.c` | Reads HID and runs the touch/pad session every 8 ms (E11 fix) | own 512 KiB stack |

## What the console log says so far (CONSOLE-LOG, build `13d875c`, hw-run-20261206-1345; not gameplay evidence)

- Neighbourhood screen: `[gl] frame 13574: 27.2 fps; per frame 36.8 ms wall, 36.8 ms cpu, 36.8 ms render (28.7 ms
  waited ...), 0.0 ms machine wait, 51 draws`. By the code, `waited` is the time **the game thread waits for the
  render thread** (`game_wait` and `wait_ns` in `android/host/d3d9_thread.c`, "Waits of the game's thread for the
  render thread"): about 78% of each frame at that screen. So on the neighbourhood screen the **render side limits the
  frame time**, not the guest (`0.0 ms machine wait`). Why it is slow (OpenGL ES driver cost per draw, GPU, upload
  path) is not measured. The emulator profile (E5) showed the opposite split (GL 0.6 to 3.5% of slow frames, the guest
  dominates), so the two environments must not be mixed. More cores help here only if render-side work (driver,
  uploads, program links) can run on another core; guest-side offload matters during start-up.
- Start-up is guest and file work: a 21.3 s frame (GL about 113 ms of it), a 291.1 s frame (GL about 41 ms) and
  `[loading] startup screen 410.4 s: 414 frames` (`hw-run-20261206-1345`). 51 two-second `[iostat]` periods spend 97.6 s
  inside the game's file copies although the earlier run had already populated `userdata/` (what it copies, and why
  again, is not logged). In the first run (`hw-run-20261206-125022`) the copy was ~88 s, then 140+ s of ~4.4 KB uncached
  writes until E10. During start-up two of the three cores have nothing to do.
- `[iostat] main cpu` reads 2.00 to 2.04 per 2.0 s window in every window of both runs, and the `[gl] frame` line prints
  `36.8 ms cpu` equal to the wall time: the per-thread CPU clock reads wall time on the console (cause UNVERIFIED), so
  those columns are not CPU utilisation and are not evidence of saturation. R1 needs a trustworthy measure first.

## Acceptance (what "done" means; thresholds are the owner's once a baseline exists)

- **R1, measure.** IMPLEMENTED (console behaviour UNVERIFIED): `[debug] thread_profile = true` in `sims2.ini`
  (default false; `package_switch_sdcard.py --ini-set debug.thread_profile=true`) logs a `[thread-profile]` line every
  2 s: for each thread its name, the cores it ran on and its share of one core (`game: core0 61% core1 3%`; `other N%`
  is what the thread's total counted beyond its cores), from `svcGetInfo(InfoType_ThreadTickCount, thread, core)` per
  core and for `TickCountInfo_Total` against `armGetSystemTick` (the deprecated info id is
  the fallback for firmware 1.0.0 to 12.1.0; if neither works the log says `unavailable (rc=0x...)` once and stops).
  Threads are discovered by `-Wl,--wrap=pthread_create` in the M3 link, which registers every pthread thread in a
  64-entry table (more are counted as `untracked`), plus `main`, `game` and `input`, named in `main.c`. What R1 does
  **not** do: it does not report idle ticks (`InfoType_IdleTickCount` only answers for the calling thread's own core)
  and it does not print `svcGetCurrentProcessorNumber` (the per-core tick counts over a window replace that one-instant
  sample); a thread made straight with `threadCreate` (other than `game`) is a blind spot; a routine that ends with
  `pthread_exit` keeps its slot until its handle is closed. The tick unit being the 19.2 MHz system tick is INFERRED.
  **The core split is probably empty on the console:** Ryujinx returns 0 for a core sub id (job `20261206-154722-ea0656`,
  EMULATOR-ONLY: every thread showed `other` only), and mesosphere's `KThread::GetCpuTime(core)` returns 0 because only debug
  kernels track per-core ticks (VERIFIED-SRC in the Atmosphere sources under `tmp/atmosphere-research`; the retail kernel
  matching it is INFERRED). So on the console R1 is expected to give each thread's CPU share (`other N%`, from
  `TickCountInfo_Total`) and **not** the core it ran on; R1 therefore does not answer open question 1 by itself.
  See `docs/sot/switch.md` (`[debug] thread_profile`), `switch/host/thread_profile.h` and
  `python3 tools/check_switch_thread_profile.py`. The run that answers open question 1 is still to be made.
- **R2, baseline.** One console run of at least 60 s on the neighbourhood screen and one in a lot, with R1 on, recorded
  in this file. The owner sets the target (per-core use and frame time) from it. No number is invented here.
- **R3, offload.** Each candidate below moves only after R2, one at a time, with the same measurement before and after
  on the console. A change that raises CPU use but not the frame rate is reverted.
- **R4, no self-wait.** Any new thread that calls into the guest runtime is covered by a host test that proves the
  caller is not the guest thread (like `switch/tests/input_pump_check.c`).
- **R5, only cores 0 to 2, no spinning.** No mask names core 3; idle threads block or use timed waits.
- **R6, documented priority.** Each thread above has a stated priority and core policy and the reason; audio stays above
  the game, helpers stay at or below the render thread, unless a measurement says otherwise.

## Candidates to move off the guest thread (not commitments; each needs R2 first)

| Candidate | Evidence it matters | Blocker |
|---|---|---|
| Background program linking | 40.7 ms to link the first program on the render thread (`[s2r-frame] frame 6`, CONSOLE-LOG hw-run-20261206-125022) | Linker contexts do not share objects on the emulator (E4); console unverified |
| Texture decode and upload | 4.4 to 8.4 ms of uploads for ~1.5 MB in frames 6 to 14 (`[s2r-gl-time]`, CONSOLE-LOG hw-run-20261206-125022) | needs R1 first |
| First-run file copy and large writes | ~88 s single-threaded copy, then E10 | helper thread for `copy_file`, larger blocks |
| Shader translation on the device | `s2r_shaderlib.bin` is missing, every shader is translated on the device (E3) | shipping the cache is simpler than threading |
| Audio mixing placement | mixes on the output's demand with urgent machine access | audio timing wins over throughput |

## Open questions

1. Do threads created on core `-2` migrate between cores 0 to 2, or does each stay on one? (R1's per-core counters are
   expected to read 0 on the retail kernel, see R1; `svcGetCurrentProcessorNumber()` answers only for the thread that
   calls it, so a thread has to sample its own core at its own wake-ups. Not done.)
2. What fraction of the game thread's time is the machine lock rather than guest code? (`machine wait` fields exist in
   `[s2r-frame]`; they need the same console baseline.)
3. Does running the render thread on a core other than the game thread's change the frame time? (A/B with
   `svcSetThreadCoreMask` through `sched_setaffinity`, after R1.)
