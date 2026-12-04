/* Switch compat: vectored file I/O as loops over pread/pwrite (newlib has no sys/uio.h). */
#ifndef SWITCH_COMPAT_SYS_UIO_H
#define SWITCH_COMPAT_SYS_UIO_H

#include <stddef.h>
#include <sys/types.h>

/* glibc (host tests) already defines it; newlib does not. */
#ifndef __iovec_defined
#define __iovec_defined 1
struct iovec {
    void *iov_base;
    size_t iov_len;
};
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Total bytes transferred; stops at the first short transfer; -1 with errno when nothing moved. */
ssize_t compat_pwritev(int descriptor, const struct iovec *segments, int count, off_t offset);
ssize_t compat_preadv(int descriptor, const struct iovec *segments, int count, off_t offset);

#ifdef __cplusplus
}
#endif

#define pwritev compat_pwritev
#define preadv compat_preadv

#endif
