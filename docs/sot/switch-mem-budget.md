# Switch M3 Memory Budget (Reproducible Calculation)

Numbers from `python3 tools/mem_budget.py` (parses `switch/platform/backing_config.h` and `M3_GAME_STACK_BYTES` from
`switch/m3/src/m3_boot.h`); the measured inputs are the console run `20261209-123838` (E16, VERIFIED-LOG). Console
memory is the process total `SIMS2_SWITCH_MEM total=3343908864` (3189 MiB); the emulator reports 3444572160.

## Components (after E16)
| Component | Size (MiB) | Source |
| :--- | ---: | :--- |
| Backing pool, largest (8 chunks of 256 MiB, `SWITCH_BACKING_POOL_BYTES`) | 2048 | `backing_config.h`; the pool is sized at boot from 4 to 8 chunks (`pool_plan.h`) |
| Backing pool, smallest (`SWITCH_BACKING_MIN_CHUNKS` = 4) | 1024 | same: the size of the E16 build |
| Host reserve kept outside the pool (`SWITCH_HOST_RESERVE_BYTES`) | 1024 | measured peak of the host beyond the pool was 686 MiB at the E16 crash |
| Host malloc beyond the pool at the E16 crash | 686 | last `[mem]` line: `host malloc 1710 MB` minus the 1024 MiB pool of that build |
| of which thread stacks (13 threads) | 226 | Atmosphere crash report of the run: game thread 64 MiB, 5 guest threads of 32 MiB, small ones |
| of which GL objects tracked by the port | 136 | textures 82, surfaces 25, buffers 29 MiB (same `[mem]` line) |
| Game thread stack (`M3_GAME_STACK_BYTES`) | 64 | `switch/m3/src/m3_boot.h` |
| Framebuffer (`1280x720x4x2`) | 7.03 | `1280*720*4*2 / 1048576` |

## What the numbers say
- `host malloc` (`mallinfo().uordblks`, `android/host/iostat.c`) **includes** the pool: the first `[mem]` line of the E16 run
  already showed 1427 MB (1024 MiB pool plus about 403 MB booted), so the old "Reading A" (pool on top of malloc) is wrong and is gone.
- With the largest pool, 3189 - 2048 = 1141 MiB are left for the host against the 686 MiB it used at the crash: 455 MiB of
  slack (`headroom_mib.slack_at_max_pool_mib`). The pool plan asks the heap, at boot, whether `chunks * 256 MiB + 1024 MiB`
  still fits in one piece and takes the largest chunk count that does (so a console whose heap is a few tens of MiB short
  of 3 GiB gets 7 chunks, 1792 MiB). Which count each run got is the `SIMS2_SWITCH_POOL` log line.
- The guest used 674 MiB committed at the crash (`guest live` 407 MiB, dlmalloc footprint 481 MiB). The 193 MiB between the
  footprint and the commit are what is outside the guest heaps: the EXE image (18 MiB), file views (a private view is a
  copy in committed guest pages), guest stacks and the game's own `VirtualAlloc` blocks.

## Emulator measurement of the new pool (EMULATOR-ONLY, build `687caf3`)
`SIMS2_SWITCH_HEAP heap_mib=3126 total_mib=3285 used_mib=3281 largest_block_mib=2016 largest_pieces_mib=3072`: the libnx heap is
`total - used at init - 2 MiB`; newlib `malloc` serves at most about 2 GiB in one block, so the pool is allocated and probed in
256 MiB blocks. With the plan's 1024 MiB reserve this gave 8 chunks (2048 MiB); the guest allocator then reached 2020 MiB
(`SIMS2_SWITCH_MEM_STRESS target=4096 reached=2020`) and the game started normally. Host malloc at game start: 2152 MB, including the pool.
The console's heap is smaller (total 3189 MiB), so its plan will probably take 7 chunks (1792 MiB); the line `SIMS2_SWITCH_HEAP` of the
next console run says.

## What can be taken out of memory during a run (the owner's question, E16)
| Candidate | MiB | Evidence | Verdict |
| :--- | ---: | :--- | :--- |
| Free space inside the chunks that hold the EXE, the DLL and the thunks | up to ~350 at 128 MiB chunks (~740 at 256) | `SIMS2_SWITCH_BACKING live=8`, `[void] mprotect commit ...` and the chunk list of the crash report | DONE: addresses are now picked inside mapped chunks first (`va_policy.h`); no RAM involved |
| Host stacks of the 5 guest threads (32 MiB each, `HOST_STACK_SIZE` in `android/host/threads.c`) | 160, about 120 recoverable at 8 MiB | crash report stack regions | NOT DONE: the real stack depth of each thread is not measured; a too small stack is a crash |
| Game thread stack (64 MiB) | up to ~50 | same | NOT DONE: same reason |
| Render ring (`[rt] render thread started (32 MB ring)`) and read cache (32 MB) | 64 | `d3d9_thread.c`, `readcache.c` | NOT DONE: both are working buffers; shrinking costs stalls |
| GL objects the port keeps (textures 82, surfaces 25, buffers 29) | 136 | `[mem]` line | NOT DONE: live resources of the frame |
| Guest dlmalloc fragmentation (footprint 481 vs live 407) | 74 | `[mem]` line | not ours to evict: it is the game's heap; trimming already returns freed pages (`freed pages returned`) |
| Unused part of an oversized pool | 0 to 1024 | `SIMS2_SWITCH_POOL` | DONE: the pool takes only what leaves the host its reserve |

## Known Switch Limits
- **Applet Mode:** `sem fonte` (not measured on hardware in this repo).
- **Title Takeover:** `sem fonte` (not measured on hardware in this repo).
- **256 MiB code-memory object:** `svcCreateCodeMemory` and `MapOwner` of 20, 64 and 128 MiB objects are verified on the
  console (the E16 run mapped 8 objects of 128 MiB); 256 MiB had not been measured on any device before build `687caf3`; the owner reports that build ran normally on the console (OWNER-REPORTED 2026-12-09, no log read yet) and its EXE chunk is a 256 MiB object, so the console accepts it (INFERRED). If the console refuses it, the first commit
  logs `SVC_FAIL svcCreateCodeMemory result=0x...` and `backing_config.h` goes back to 128 MiB chunks (`SWITCH_CHUNK_BYTES` `128u << 20`, `SWITCH_BACKING_POOL_BYTES` `1024ull << 20`).

## Source answer (`mallinfo().uordblks` vs the backing pool)
- `android/host/iostat.c`: `host malloc N MB` prints `mallinfo().uordblks` (bytes currently allocated through malloc).
- `switch/platform/svc_port_libnx.c`: the pool is `chunks` separate `aligned_alloc(4096, SWITCH_CHUNK_BYTES)` blocks (one per
  chunk; a single 2 GiB aligned block did not fit in the emulator, job `20261205-165136-47ec56`), so the pool is part of `uordblks`.
- In the 2026-12-05 console run (`docs/sot/switch-hw-run-20261205.md`), `SVC_FAIL svcCreateCodeMemory result=0xce01` (`KernelError_ResourceExhausted`) occurred at `chunk=0x3DD4800000 live=10 budget=384 free=374` (`mprotect commit A0000000+0120F000 failed: I/O error`). Therefore, it is **not** the first commit that failed (10 chunks / 20 MiB mapped before failure), and the applet-vs-title memory hypothesis is **not supported by this log** (pool budget and host memory were not exhausted).

## `reference/libnx` CodeMemory API facts (no conclusions beyond cited lines)
Note: `nx/source/kernel/code_memory.c` does not exist in `reference/libnx`; libnx's kernel `CodeMemory` usage lives in `nx/source/kernel/jit.c` and `nx/include/switch/kernel/svc.h`:
1. **Syscalls & privilege (`svc.h:1174-1188`, `jit.c:16-18`):** `svcCreateCodeMemory(Handle* code_handle, void* src_addr, u64 size)` (`0x4B`, `[4.0.0+]`) and `svcControlCodeMemory(Handle code_handle, CodeMapOperation op, void* dst_addr, u64 size, u64 perm)` (`0x4C`, `[4.0.0+]`) are privileged syscalls guarded by `envIsSyscallHinted(0x4B)` / `envIsSyscallHinted(0x4C)`. `jit.c:16` notes that on `[5.0.0+]` `svcControlCodeMemory` errors if used under the same process that owns the object unless a kernel patch is present.
2. **Operations & permissions (`svc.h:41-42,129-134`, `jit.c:65,72`):** `CodeMapOperation` defines `MapOwner=0`, `MapSlave=1`, `UnmapOwner=2`, `UnmapSlave=3`; `MemType_CodeReadOnly=0x14` and `MemType_CodeWritable=0x15` are mapped during `svcControlCodeMemory`. In `jit.c:65,72`, `MapOwner` passes `Perm_Rw` and `MapSlave` passes `Perm_Rx`.
3. **Size, source & destination alignment (`jit.c:31-32,60,64,71`):** `jit.c` rounds `size` to `0x1000` (`(size + 0xFFF) &~ 0xFFF`), allocates `src_addr` with `__libnx_aligned_alloc(0x1000, size)`, and selects `dst_addr` via `virtmemFindCodeMemory(j->size, 0x1000)` before calling `svcCreateCodeMemory` / `svcControlCodeMemory`.
4. **Restrição de capability/`hbloader` e exigência de região (`alias`/`stack`/`ASLR`) para `0xA0000000` no Horizon OS:** `[sem fonte]` no `reference/libnx` além do acima.
