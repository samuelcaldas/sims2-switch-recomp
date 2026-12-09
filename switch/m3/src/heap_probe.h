#ifndef SWITCH_M3_HEAP_PROBE_H
#define SWITCH_M3_HEAP_PROBE_H

#include <stddef.h>

#define HEAP_FACTS_CAPACITY 256

/* The chunk count the heap can spare for the guest backing pool (E16): pool_plan.h driven by a probe that allocates
 * chunk-sized aligned blocks, the way the pool itself is allocated, and frees them again. */
size_t heap_probe_pool_chunks(void);

/* Writes the SIMS2_SWITCH_HEAP line: heap bounds, process memory, malloc state, and the largest single block and the
 * largest run of chunk-sized blocks the heap can give right now (nothing is touched; every probe is freed). */
void heap_probe_describe(char *out, size_t capacity);

#endif
