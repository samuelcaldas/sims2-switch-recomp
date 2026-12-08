#define _POSIX_C_SOURCE 200809L
#include "file_log.h"
#include "../host/rename_replace.h"   /* by path: the M3 NRO and the host checks compile this file without -Ihost */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char TRUNC_LINE[] = "LOG TRUNCATED\n";

void file_log_init(struct file_log *log, const struct file_log_sink *sink, size_t max_bytes)
{
    log->sink = sink;
    log->fp = NULL;
    log->lock_fn = NULL;
    log->unlock_fn = NULL;
    log->lock_ctx = NULL;
    log->written = 0;
    log->max_bytes = max_bytes ? max_bytes : SIMS2_FILE_LOG_MAX_BYTES;
    log->disabled = (sink == NULL || sink->write_fn == NULL) ? 1 : 0;
}

void file_log_set_lock(struct file_log *log, void (*lock_fn)(void *), void (*unlock_fn)(void *), void *ctx)
{
    if (!log)
        return;
    log->lock_fn = lock_fn;
    log->unlock_fn = unlock_fn;
    log->lock_ctx = ctx;
}

static void write_raw(struct file_log *log, const char *data, size_t len, int do_flush)
{
    void *ctx = log->fp ? log->fp : log->sink->ctx;
    if (log->sink->write_fn(ctx, data, len) != 0) {
        log->disabled = 1;
        return;
    }
    log->written += len;
    if (do_flush && log->sink->flush_fn)
        log->sink->flush_fn(ctx);
}

void file_log_write(struct file_log *log, const char *line)
{
    if (!log || !line)
        return;
    if (log->lock_fn)
        log->lock_fn(log->lock_ctx);
    else if (log->sink && log->sink->lock_fn)
        log->sink->lock_fn(log->sink->ctx);
    if (!log->disabled) {
        size_t len = strlen(line);
        size_t needed = len + 1;
        if (log->written + needed > log->max_bytes) {
            write_raw(log, TRUNC_LINE, sizeof(TRUNC_LINE) - 1, 1);
            log->disabled = 1;
        } else {
            write_raw(log, line, len, 0);
            if (!log->disabled)
                write_raw(log, "\n", 1, 1);
        }
    }
    if (log->unlock_fn)
        log->unlock_fn(log->lock_ctx);
    else if (log->sink && log->sink->unlock_fn)
        log->sink->unlock_fn(log->sink->ctx);
}

void file_log_close(struct file_log *log)
{
    if (!log)
        return;
    if (log->fp) {
        fclose((FILE *)log->fp);
        log->fp = NULL;
    }
    log->disabled = 1;
}

static int posix_write(void *ctx, const char *data, size_t len)
{
    FILE *fp = (FILE *)ctx;
    return fwrite(data, 1, len, fp) == len ? 0 : -1;
}

static void posix_flush(void *ctx)
{
    FILE *fp = (FILE *)ctx;
    fflush(fp);
    fsync(fileno(fp));
}

static const struct file_log_sink posix_sink = { NULL, posix_write, posix_flush, NULL, NULL };

static void rotate_prev(const char *path)
{
    char prev[512];
    size_t len = strlen(path);
    if (len + 6 >= sizeof(prev))
        return;
    if (len > 4 && strcmp(path + len - 4, ".txt") == 0)
        snprintf(prev, sizeof(prev), "%.*s.prev.txt", (int)(len - 4), path);
    else
        snprintf(prev, sizeof(prev), "%s.prev", path);
    (void)rename_replace(path, prev);   /* libnx's rename keeps an existing .prev: the first rotated log stayed */
}

int file_log_open_posix(struct file_log *log, const char *path)
{
    const char *target = path ? path : SIMS2_FILE_LOG_DEFAULT_PATH;
    rotate_prev(target);
    FILE *fp = fopen(target, "wb");
    if (!fp) {
        file_log_init(log, NULL, 0);
        return -1;
    }
    file_log_init(log, &posix_sink, SIMS2_FILE_LOG_MAX_BYTES);
    log->fp = fp;
    return 0;
}
