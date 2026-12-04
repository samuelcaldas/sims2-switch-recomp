#ifndef SWITCH_PLATFORM_BACKING_CONFIG_H
#define SWITCH_PLATFORM_BACKING_CONFIG_H

/*
 * Sizing of the Switch guest window backing (M3, ADR 0004). The backing is
 * mapped in whole chunks, one code-memory object and one kernel handle each,
 * so the handle budget follows from the pool and cannot disagree with it.
 */
#define SWITCH_CHUNK_BYTES (2u << 20)
#define SWITCH_BACKING_POOL_BYTES (768ull << 20)
#define SWITCH_HANDLE_BUDGET (SWITCH_BACKING_POOL_BYTES / SWITCH_CHUNK_BYTES)

#endif
