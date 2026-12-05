#ifndef SIMS2_SWITCH_FILE_LOG_H
#define SIMS2_SWITCH_FILE_LOG_H

#include <stddef.h>

#define SIMS2_FILE_LOG_MAX_BYTES (1024u * 1024u)
#define SIMS2_FILE_LOG_DEFAULT_PATH "sdmc:/switch/sims2/sims2-log.txt"

struct file_log_sink {
    void *ctx;
    int (*write_fn)(void *ctx, const char *data, size_t len);
    void (*flush_fn)(void *ctx);
    void (*lock_fn)(void *ctx);
    void (*unlock_fn)(void *ctx);
};

struct file_log {
    const struct file_log_sink *sink;
    void *fp;
    void (*lock_fn)(void *ctx);
    void (*unlock_fn)(void *ctx);
    void *lock_ctx;
    size_t written;
    size_t max_bytes;
    int disabled;
};

void file_log_init(struct file_log *log, const struct file_log_sink *sink, size_t max_bytes);
void file_log_set_lock(struct file_log *log, void (*lock_fn)(void *), void (*unlock_fn)(void *), void *ctx);
void file_log_write(struct file_log *log, const char *line);
void file_log_close(struct file_log *log);

/* Open/truncate path on SDMC/POSIX (rotating previous log to .prev.txt); 0 on ok, -1 on fail. */
int file_log_open_posix(struct file_log *log, const char *path);

#endif
