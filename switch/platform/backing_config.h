#ifndef SWITCH_PLATFORM_BACKING_CONFIG_H
#define SWITCH_PLATFORM_BACKING_CONFIG_H

/*
 * Sizing of the Switch guest window backing (M3, Option b in
 * docs/sot/switch-codememory-options.md). The console cap of 10 live
 * CodeMemory objects (SIMS2_CM_PROBE_2M count=10 result=0xce01,
 * hw-run-20261205-104451) is Atmosphere 1.12.2 SlabCountKCodeMemory=10
 * (kern_init_slab_setup.hpp:29). The cap counts objects, not bytes, so the
 * pool uses 8 objects of 128 MiB (1 GiB) and leaves 2 slots for any other
 * CodeMemory user. MapOwner of a 128 MiB object is NOT measured on hardware
 * yet (R3 probe). Pool = SWITCH_CODEMEM_MAX_OBJECTS * chunk = 1024 MiB. 8 x 256 MiB (2 GiB) failed at bind in the
 * emulator (job 20261205-165136-47ec56: host-stage-failed bind).
 */
#define SWITCH_CODEMEM_MAX_OBJECTS 8u
#define SWITCH_CHUNK_BYTES (128u << 20)
#define SWITCH_BACKING_POOL_BYTES (1024ull << 20)
#define SWITCH_HANDLE_BUDGET (SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES)

#endif
