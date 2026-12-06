/* E1: the block cache must write back even where fcntl(F_DUPFD) is unsupported.
 *
 * libnx's fcntl() answers every command except F_GETFL/F_SETFL with the value
 * EOPNOTSUPP (95) instead of -1, so the cache took 95 for a duplicated
 * descriptor, wrote to whatever fd 95 was (here a read-only one: EBADF, data
 * lost) and closed it afterwards. Build: see tools/check_readcache_no_fd_dup.py. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#define VOID_READCACHE_NO_FD_DUP 1
int libnx_fcntl(int fd, int cmd, ...);
#define fcntl libnx_fcntl
#define RC_SLOTS 8u
#include "../android/host/readcache.c"
#undef fcntl
#include <assert.h>

#define LIBNX_EOPNOTSUPP 95
static int failed_write_backs;

int libnx_fcntl(int fd, int cmd, ...)
{
    (void)fd;
    return cmd == F_GETFL || cmd == F_SETFL ? 0 : LIBNX_EOPNOTSUPP;
}
const char *void_data_dir(void) { return "/tmp"; }
void void_log(const char *format, ...)
{
    failed_write_backs += strstr(format, "write-back") != NULL;
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}
uint64_t void_stat_now(void) { return 1; }
void void_stat_add(int kind, uint64_t ns, uint64_t bytes) { (void)kind; (void)ns; (void)bytes; }
void dircache_changed(const char *path) { (void)path; }
void void_blocking_begin(void) {}
void void_blocking_end(void) {}

static void occupy_descriptor(int number)
{
    int readonly = open("/dev/null", O_RDONLY);
    assert(readonly >= 0 && dup2(readonly, number) == number);
    close(readonly);
}

/* E10: on the console the cache stayed off: its write-back descriptor is a second open of the path, and
 * Horizon refuses a second write open of a file the game already holds (here: mode 0444 after the open),
 * so every WriteFile of the game's copy phase went to the SD card as a ~4 KB write of ~1 ms. The writer's
 * own descriptor must serve then; the game flushes the key before it closes the handle. */
static void reopen_refused(const char *path)
{
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    assert(fd >= 0);
    assert(chmod(path, 0444) == 0);
    uint64_t key = void_readcache_key(path);
    const char text[] = "copied by the game, 4 KB at a time";
    assert(void_readcache_pwrite(fd, key, path, text, sizeof text, 0) == sizeof text);
    assert(void_readcache_pwrite(fd, key, path, text, sizeof text, sizeof text) == sizeof text);
    void_readcache_flush_key(key);                /* file_destroy: flush, then close */
    close(fd);
    char back[2 * sizeof text] = {0};
    int check = open(path, O_RDONLY);
    assert(check >= 0 && pread(check, back, sizeof back, 0) == (ssize_t)sizeof back);
    close(check);
    assert(!memcmp(back, text, sizeof text) && !memcmp(back + sizeof text, text, sizeof text));
    assert(failed_write_backs == 0);
    chmod(path, 0600);
    unlink(path);
    puts("PASS: write-back through the writer's descriptor when a second open is refused");
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    const char *path = argv[1];
    occupy_descriptor(LIBNX_EOPNOTSUPP);
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    assert(fd >= 0);
    uint64_t key = void_readcache_key(path);
    rc_state = 1;
    flusher_started = 1;
    const char text[] = "audio errors go here";
    assert(void_readcache_pwrite(fd, key, path, text, sizeof text, 0) == sizeof text);
    close(fd);                                  /* the game closes its handle first */
    void_readcache_flush_key(key);
    char back[sizeof text] = {0};
    int check = open(path, O_RDONLY);
    assert(check >= 0 && pread(check, back, sizeof back, 0) == (ssize_t)sizeof back);
    close(check);
    assert(failed_write_backs == 0);
    assert(!memcmp(back, text, sizeof text));
    struct stat other;
    assert(fstat(LIBNX_EOPNOTSUPP, &other) == 0);   /* nobody else's descriptor was closed */
    unlink(path);
    puts("PASS: write-back without F_DUPFD");
    reopen_refused(argv[2]);
    return 0;
}
