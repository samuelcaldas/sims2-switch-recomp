#ifndef SWITCH_PLATFORM_BACKING_CONFIG_H
#define SWITCH_PLATFORM_BACKING_CONFIG_H

/*
 * Sizing of the Switch guest window backing (M3, Option b in docs/sot/switch-codememory-options.md).
 *
 * The console caps live CodeMemory objects at 10 (SIMS2_CM_PROBE_2M count=10 result=0xce01, hw-run-20261205-104451):
 * Atmosphere 1.12.2 SlabCountKCodeMemory=10 (kern_init_slab_setup.hpp:29). The cap counts objects, not bytes, so the
 * pool is at most 8 objects (2 slots stay free for any other CodeMemory user) of SWITCH_CHUNK_BYTES each.
 *
 * 8 x 128 MiB (1 GiB) ran out in the first in-game console run (E16, run 20261209-123838: 5 arena chunks full at
 * 658 MB committed, 3 chunks holding only the EXE, ijl15.dll and the thunks): the guest aborted on a failed 4 MiB
 * HeapAlloc. The chunk is now 256 MiB and the pool is sized at boot from the memory the host can still spare
 * (switch/platform/pool_plan.h): SWITCH_BACKING_MIN_CHUNKS to SWITCH_CODEMEM_MAX_OBJECTS chunks, each allocated
 * separately (a single 2 GiB aligned block did not fit in the emulator, job 20261205-165136-47ec56).
 *
 * SWITCH_HOST_RESERVE_BYTES is what the rest of the process keeps outside the pool: the console run above used
 * 686 MB of host malloc beyond the 1024 MB pool at the point of the crash (226 MB of them thread stacks).
 */
#define SWITCH_CODEMEM_MAX_OBJECTS 8u
#define SWITCH_CHUNK_BYTES (256u << 20)
#define SWITCH_BACKING_POOL_BYTES (2048ull << 20)
#define SWITCH_HANDLE_BUDGET (SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES)
#define SWITCH_BACKING_MIN_CHUNKS 4u
#define SWITCH_HOST_RESERVE_BYTES (1024ull << 20)

#endif
