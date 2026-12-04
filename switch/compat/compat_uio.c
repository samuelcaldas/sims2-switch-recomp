/* Switch compat: vectored I/O over pread/pwrite. */
#include <errno.h>
#include <unistd.h>
#include <sys/uio.h>

#undef pwritev
#undef preadv

typedef ssize_t (*TransferFunction)(int, void *, size_t, off_t);

static ssize_t write_segment(int descriptor, void *buffer, size_t length, off_t offset)
{
    return pwrite(descriptor, buffer, length, offset);
}

static ssize_t transfer_all(TransferFunction transfer, int descriptor, const struct iovec *segments,
                            int count, off_t offset)
{
    ssize_t total = 0;
    if (count < 0 || (count > 0 && !segments)) {
        errno = EINVAL;
        return -1;
    }
    for (int index = 0; index < count; index++) {
        ssize_t moved = transfer(descriptor, segments[index].iov_base, segments[index].iov_len, offset + total);
        if (moved < 0)
            return total ? total : -1;
        total += moved;
        if ((size_t)moved < segments[index].iov_len)
            break;
    }
    return total;
}

ssize_t compat_pwritev(int descriptor, const struct iovec *segments, int count, off_t offset)
{
    return transfer_all(write_segment, descriptor, segments, count, offset);
}

ssize_t compat_preadv(int descriptor, const struct iovec *segments, int count, off_t offset)
{
    return transfer_all(pread, descriptor, segments, count, offset);
}
