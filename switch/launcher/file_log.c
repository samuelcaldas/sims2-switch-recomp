#define _POSIX_C_SOURCE 200809L
#include "file_log.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char TRUNC_LINE[] = "LOG TRUNCATED\n";

void file_log_init(struct file_log *log, const struct file_log_sink *sink, size_t max_bytes)
{
    log->sink = sink;
    log->written = 0;
    log->max_bytes = max_bytes ? max_bytes : SIMS2_FILE_LOG_MAX_BYTES;
    log->disabled = (sink == NULL || sink->write_fn == NULL) ? 1 : 0;
}

static void write_raw(struct file_log *log, const char *data, size_t len, int do_flush)
{
    if (log->sink->write_fn(log->sink->ctx, data, len) != 0) {
        log->disabled = 1;
        return;
    }
    log->written += len;
    if (do_flush && log->sink->flush_fn)
        log->sink->flush_fn(log->sink->ctx);
}

void file_log_write(struct file_log *log, const char *line)
{
    if (!log || log->disabled || !line)
        return;
    size_t len = strlen(line);
    size_t needed = len + 1;
    if (log->written + needed > log->max_bytes) {
        write_raw(log, TRUNC_LINE, sizeof(TRUNC_LINE) - 1, 1);
        log->disabled = 1;
        return;
    }
    write_raw(log, line, len, 0);
    if (!log->disabled)
        write_raw(log, "\n", 1, 1);
}

void file_log_close(struct file_log *log)
{
    if (log)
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

static struct file_log_sink posix_sink = { NULL, posix_write, posix_flush };

int file_log_open_posix(struct file_log *log, const char *path)
{
    FILE *fp = fopen(path ? path : SIMS2_FILE_LOG_DEFAULT_PATH, "wb");
    if (!fp) {
        file_log_init(log, NULL, 0);
        return -1;
    }
    posix_sink.ctx = fp;
    file_log_init(log, &posix_sink, SIMS2_FILE_LOG_MAX_BYTES);
    return 0;
}
