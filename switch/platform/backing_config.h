#ifndef SWITCH_PLATFORM_BACKING_CONFIG_H
#define SWITCH_PLATFORM_BACKING_CONFIG_H

/*
 * Sizing of the Switch guest window backing (M3, Option b in
 * docs/sot/switch-codememory-options.md). The console cap of 10 live
 * CodeMemory objects (SIMS2_CM_PROBE_2M count=10 result=0xce01,
 * hw-run-20261205-104451) is Atmosphere 1.12.2 SlabCountKCodeMemory=10
 * (kern_init_slab_setup.hpp:29). The cap counts objects, not bytes, so the
 * pool uses 8 objects of 256 MiB (2 GiB) and leaves 2 slots for any other
 * CodeMemory user. MapOwner of a 256 MiB object is NOT measured on hardware
 * yet (R3 probe). Pool = SWITCH_CODEMEM_MAX_OBJECTS * chunk = 2048 MiB.
 */
#define SWITCH_CODEMEM_MAX_OBJECTS 8u
#define SWITCH_CHUNK_BYTES (256u << 20)
#define SWITCH_BACKING_POOL_BYTES (2048ull << 20)
#define SWITCH_HANDLE_BUDGET (SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES)

#endif
