/* Host stand-in for the libnx pieces used by svc_port_libnx.c. Test fixture only. */
#ifndef LIBNX_STUB_SWITCH_H
#define LIBNX_STUB_SWITCH_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t Result;
typedef uint64_t u64;
typedef uint32_t u32;
typedef struct VirtmemReservation VirtmemReservation;

#define R_VALUE(result) ((u32)(result))
#define R_FAILED(result) ((result) != 0)
#define Perm_Rw 3u

/* Test controls and observations. */
extern Result stub_map_result;
extern Result stub_unmap_result;
extern Result stub_permission_result;
extern int stub_reservation_available;
extern int stub_debug_string_calls;

void virtmemLock(void);
void virtmemUnlock(void);
VirtmemReservation *virtmemAddReservation(void *mem, size_t size);
void virtmemRemoveReservation(VirtmemReservation *reservation);
Result svcMapPhysicalMemory(void *address, u64 size);
Result svcUnmapPhysicalMemory(void *address, u64 size);
Result svcSetMemoryPermission(void *address, u64 size, u32 permission);
Result svcOutputDebugString(const char *text, u64 size);

#endif
