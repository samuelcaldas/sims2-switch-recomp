/* Switch compat: memory mapping on heap blocks (newlib has no sys/mman.h).
 * The macros rename the calls so host tests can include this header without clashing with the host libc.
 * Contract: anonymous and private-file mappings are zeroed, page-aligned heap blocks; MAP_FIXED and writable
 * MAP_SHARED are rejected; mprotect is a no-op because heap blocks carry no protection. */
#ifndef SWITCH_COMPAT_SYS_MMAN_H
#define SWITCH_COMPAT_SYS_MMAN_H

#include <stddef.h>
#include <sys/types.h>

#define PROT_NONE 0x0
#define PROT_READ 0x1
#define PROT_WRITE 0x2
#define PROT_EXEC 0x4

#define MAP_SHARED 0x01
#define MAP_PRIVATE 0x02
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON MAP_ANONYMOUS
#define MAP_NORESERVE 0x4000
#define MAP_FAILED ((void *)-1)

#define MADV_NORMAL 0
#define MADV_RANDOM 1
#define MADV_SEQUENTIAL 2
#define MADV_WILLNEED 3
#define MADV_DONTNEED 4

#ifdef __cplusplus
extern "C" {
#endif

void *compat_mmap(void *address, size_t length, int protection, int flags, int descriptor, off_t offset);
int compat_munmap(void *address, size_t length);
int compat_mprotect(void *address, size_t length, int protection);
int compat_madvise(void *address, size_t length, int advice);
int compat_mincore(void *address, size_t length, unsigned char *residency);

#ifdef __cplusplus
}
#endif

#define mmap compat_mmap
#define munmap compat_munmap
#define mprotect compat_mprotect
#define madvise compat_madvise
#define mincore compat_mincore

#endif
