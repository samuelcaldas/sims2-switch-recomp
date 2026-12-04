/* Host stand-in for the libnx pieces used by svc_port_libnx.c. Test fixture only. */
#ifndef LIBNX_STUB_SWITCH_H
#define LIBNX_STUB_SWITCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t Result;
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint32_t Handle;
typedef struct VirtmemReservation VirtmemReservation;

#define R_VALUE(result) ((u32)(result))
#define R_FAILED(result) ((result) != 0)
#define Perm_Rw 3u
#define INVALID_HANDLE ((Handle)0)
#define CUR_PROCESS_HANDLE ((Handle)0xFFFF8001)

typedef enum {
    InfoType_AliasRegionAddress = 2,
    InfoType_AliasRegionSize = 3,
    InfoType_HeapRegionAddress = 4,
    InfoType_HeapRegionSize = 5,
    InfoType_AslrRegionAddress = 12,
    InfoType_AslrRegionSize = 13,
    InfoType_StackRegionAddress = 14,
    InfoType_StackRegionSize = 15,
    InfoType_AliasRegionExtraSize = 28,
} InfoType;

typedef enum {
    CodeMapOperation_MapOwner = 0,
    CodeMapOperation_MapSlave = 1,
    CodeMapOperation_UnmapOwner = 2,
    CodeMapOperation_UnmapSlave = 3,
} CodeMapOperation;

/* Test controls and observations. */
extern Result stub_map_result;
extern Result stub_unmap_result;
extern Result stub_permission_result;
extern int stub_reservation_available;
extern int stub_debug_string_calls;
extern bool stub_code_memory_hinted;
extern const u64 *stub_aslr_candidates; /* consumed in order by virtmemFindAslr; 0 ends the list */
extern int stub_open_handles;
extern int stub_map_owner_calls;
extern int stub_unmap_owner_calls;
extern void *stub_last_source;
extern void *stub_last_reservation_base;
extern u64 stub_last_find_size;

void virtmemLock(void);
void virtmemUnlock(void);
VirtmemReservation *virtmemAddReservation(void *mem, size_t size);
void virtmemRemoveReservation(VirtmemReservation *reservation);
void *virtmemFindAslr(size_t size, size_t guard_size);
bool envIsSyscallHinted(unsigned svc);
Result svcGetInfo(u64 *out, InfoType type, Handle handle, u64 sub_type);
Result svcCreateCodeMemory(Handle *out, void *source, u64 size);
Result svcControlCodeMemory(Handle handle, CodeMapOperation operation, void *destination, u64 size, u64 permission);
Result svcCloseHandle(Handle handle);
Result svcSetMemoryPermission(void *address, u64 size, u32 permission);
Result svcOutputDebugString(const char *text, u64 size);

#endif
