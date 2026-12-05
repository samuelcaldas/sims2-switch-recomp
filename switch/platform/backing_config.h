#ifndef SWITCH_PLATFORM_BACKING_CONFIG_H
#define SWITCH_PLATFORM_BACKING_CONFIG_H

/*
 * Sizing of the Switch guest window backing (M3, Option b in
 * docs/sot/switch-codememory-options.md). Console probe
 * (hw-run-20261205-104451/sims2-log.txt) measured SIMS2_CM_PROBE_2M count=10
 * result=0xce01 (kernel cap of 10 live CodeMemory objects) and
 * SIMS2_CM_PROBE_64M result=0x0 (create-only; MapOwner at 64 MiB is NOT
 * probed on hardware yet). Pool = SWITCH_CODEMEM_MAX_OBJECTS * chunk = 640 MiB.
 */
#define SWITCH_CODEMEM_MAX_OBJECTS 10u
#define SWITCH_CHUNK_BYTES (64u << 20)
#define SWITCH_BACKING_POOL_BYTES (640ull << 20)
#define SWITCH_HANDLE_BUDGET (SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES)

#endif
