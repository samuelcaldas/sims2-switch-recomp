/* Host test for switch/compat mmap and vectored I/O shims. Build: -Iswitch/compat/include only. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/uio.h>

#define FILE_BYTES 5000
#define PAGE 4096
#define CAPACITY 1024

static int failures;

static void expect(int condition, const char *what)
{
    if (condition)
        return;
    printf("FAIL %s\n", what);
    failures++;
}

static int all_zero(const unsigned char *bytes, size_t length)
{
    for (size_t index = 0; index < length; index++)
        if (bytes[index])
            return 0;
    return 1;
}

static int make_file(char *path)
{
    int descriptor = mkstemp(path);
    unsigned char content[FILE_BYTES];
    for (int index = 0; index < FILE_BYTES; index++)
        content[index] = (unsigned char)(index % 251 + 1);
    if (descriptor < 0 || write(descriptor, content, FILE_BYTES) != FILE_BYTES)
        exit(2);
    return descriptor;
}

static int matches_file(const unsigned char *bytes)
{
    for (int index = 0; index < FILE_BYTES; index++)
        if (bytes[index] != (unsigned char)(index % 251 + 1))
            return 0;
    return 1;
}

static void test_anonymous(void)
{
    expect(mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED && errno == EINVAL, "zero length");
    unsigned char *one = mmap(NULL, 1, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    expect(one != MAP_FAILED && ((size_t)one % PAGE) == 0 && all_zero(one, PAGE), "one byte mapping");
    void *many[16];
    for (int index = 0; index < 16; index++) {
        many[index] = mmap(NULL, 3 * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        expect(many[index] != MAP_FAILED && ((size_t)many[index] % PAGE) == 0 && all_zero(many[index], 3 * PAGE), "many mapping");
    }
    memset(one, 7, PAGE);
    expect(madvise(one, PAGE, MADV_DONTNEED) == 0 && all_zero(one, PAGE), "madvise zeroes anonymous");
    unsigned char vec[3] = {0, 0, 0};
    expect(mincore(many[0], 3 * PAGE, vec) == 0 && vec[0] == 1 && vec[1] == 1 && vec[2] == 1, "mincore resident");
    expect(mprotect(one, PAGE, PROT_READ) == 0, "mprotect returns 0");
    for (int index = 0; index < 16; index++)
        expect(munmap(many[index], 3 * PAGE) == 0, "munmap live");
    expect(munmap(one, 1) == 0, "munmap one");
}

static void test_file_mappings(int descriptor)
{
    unsigned char *copy = mmap(NULL, FILE_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE, descriptor, 0);
    expect(copy != MAP_FAILED && matches_file(copy) && all_zero(copy + FILE_BYTES, 2 * PAGE - FILE_BYTES), "private file mapping");
    expect(madvise(copy, FILE_BYTES, MADV_DONTNEED) == 0 && matches_file(copy), "madvise keeps file bytes");
    unsigned char *shared = mmap(NULL, FILE_BYTES, PROT_READ, MAP_SHARED, descriptor, 0);
    expect(shared != MAP_FAILED && matches_file(shared), "read-only shared file mapping");
    expect(mmap(NULL, FILE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, descriptor, 0) == MAP_FAILED && errno == ENOTSUP, "writable shared");
    expect(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE | MAP_FIXED, descriptor, 0) == MAP_FAILED && errno == EINVAL, "MAP_FIXED");
    expect(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, descriptor, 1) == MAP_FAILED && errno == EINVAL, "unaligned offset");
    unsigned char *tail = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, descriptor, PAGE);
    expect(tail != MAP_FAILED && tail[0] == (unsigned char)(PAGE % 251 + 1) && all_zero(tail + (FILE_BYTES - PAGE), PAGE - (FILE_BYTES - PAGE)), "offset mapping");
    expect(munmap(copy, FILE_BYTES) == 0 && munmap(shared, FILE_BYTES) == 0 && munmap(tail, PAGE) == 0, "munmap files");
}

static void test_table_and_errors(void)
{
    int local = 0;
    expect(munmap(&local, sizeof local) == -1 && errno == EINVAL, "munmap stack pointer");
    static void *held[CAPACITY];
    int count = 0;
    while (count < CAPACITY && (held[count] = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)) != MAP_FAILED)
        count++;
    expect(count == CAPACITY, "table holds 1024");
    expect(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED && errno == ENOMEM, "1025th mapping ENOMEM");
    for (int index = 0; index < count; index++)
        munmap(held[index], PAGE);
    void *again = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    expect(again != MAP_FAILED, "slot reusable after munmap");
}

static void test_vectored(char *path)
{
    int descriptor = open(path, O_RDWR | O_TRUNC);
    char first[] = "abc", second[] = "defgh", third[] = "i";
    struct iovec segments[3] = {{first, 3}, {second, 5}, {third, 1}};
    char back[10] = {0};
    expect(pwritev(descriptor, segments, 3, 0) == 9, "pwritev total");
    expect(pread(descriptor, back, 9, 0) == 9 && memcmp(back, "abcdefghi", 9) == 0, "pwritev order");
    char left[4], right[8] = {0};
    struct iovec read_segments[2] = {{left, 4}, {right, 8}};
    expect(preadv(descriptor, read_segments, 2, 0) == 9 && memcmp(left, "abcd", 4) == 0 && memcmp(right, "efghi", 5) == 0, "preadv short stop");
    expect(pwritev(descriptor, segments, 0, 0) == 0, "pwritev zero segments");
    int read_only = open(path, O_RDONLY);
    errno = 0;
    expect(pwritev(read_only, segments, 3, 0) == -1, "failed write returns -1");
    close(read_only);
    close(descriptor);
}

int main(void)
{
    char path[] = "/tmp/compat_mman_checkXXXXXX";
    int descriptor = make_file(path);
    test_anonymous();
    test_file_mappings(descriptor);
    test_table_and_errors();
    test_vectored(path);
    close(descriptor);
    unlink(path);
    if (failures)
        return 1;
    printf("compat_mman checks passed\n");
    return 0;
}
