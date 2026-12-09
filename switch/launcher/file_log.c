#define _POSIX_C_SOURCE 200809L
#include "file_log.h"
#include "../host/rename_replace.h"   /* by path: the M3 NRO and the host checks compile this file without -Ihost */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char TRUNC_LINE[] = "LOG TRUNCATED\n";
#define ROLL_NOTICE_BYTES 64u   /* "SIMS2_SWITCH_LOG_ROLL n=4294967295 dropped_lines=4294967295\n" is 60 */

void file_log_init(struct file_log *log, const struct file_log_sink *sink, size_t segment_bytes)
{
    log->sink = sink;
    log->fp = NULL;
    log->lock_fn = NULL;
    log->unlock_fn = NULL;
    log->lock_ctx = NULL;
    log->written = 0;
    log->segment_bytes = segment_bytes ? segment_bytes : SIMS2_FILE_LOG_SEGMENT_BYTES;
    log->rolls = 0;
    log->dropped_lines = 0;
    log->path[0] = '\0';
    log->older_path[0] = '\0';
    log->header[0] = '\0';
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

static void lock(struct file_log *log)
{
    if (log->lock_fn)
        log->lock_fn(log->lock_ctx);
    else if (log->sink && log->sink->lock_fn)
        log->sink->lock_fn(log->sink->ctx);
}

static void unlock(struct file_log *log)
{
    if (log->unlock_fn)
        log->unlock_fn(log->lock_ctx);
    else if (log->sink && log->sink->unlock_fn)
        log->sink->unlock_fn(log->sink->ctx);
}

void file_log_set_segment_header(struct file_log *log, const char *line)
{
    if (!log)
        return;
    lock(log);
    snprintf(log->header, sizeof log->header, "%s", line ? line : "");
    log->header[strcspn(log->header, "\r\n")] = '\0';
    unlock(log);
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

/* What a rolled segment starts with (the header line and the roll notice), set aside in every segment. */
static size_t preamble_bytes(const struct file_log *log)
{
    return log->header[0] == '\0' ? 0 : strlen(log->header) + 1 + ROLL_NOTICE_BYTES;
}

/* The longest line any segment can hold after its preamble. */
static size_t longest_line(const struct file_log *log)
{
    size_t reserved = preamble_bytes(log);
    return log->segment_bytes > reserved ? log->segment_bytes - reserved : 0;
}

/* A rolled segment starts with the header (the build id) and a notice of where lines were dropped. */
static void begin_segment(struct file_log *log)
{
    char notice[ROLL_NOTICE_BYTES];
    if (log->header[0] == '\0')
        return;
    write_raw(log, log->header, strlen(log->header), 0);
    write_raw(log, "\n", 1, 0);
    snprintf(notice, sizeof notice, "SIMS2_SWITCH_LOG_ROLL n=%u dropped_lines=%u\n", log->rolls, log->dropped_lines);
    write_raw(log, notice, strlen(notice), 1);
}

/* Makes room for needed bytes in the current segment, rolling it when it is full. 0: do not write the line. */
static int make_room(struct file_log *log, size_t needed)
{
    if (needed > longest_line(log)) {
        log->dropped_lines++;
        return 0;
    }
    if (log->written + needed <= log->segment_bytes)
        return 1;
    if (log->sink->roll_fn != NULL && log->sink->roll_fn(log) == 0) {
        log->written = 0;
        log->rolls++;
        begin_segment(log);
        return !log->disabled;
    }
    write_raw(log, TRUNC_LINE, sizeof(TRUNC_LINE) - 1, 1);
    log->disabled = 1;
    return 0;
}

static void append_line(struct file_log *log, const char *line)
{
    size_t length = strlen(line);
    if (!make_room(log, length + 1))
        return;
    write_raw(log, line, length, 0);
    if (!log->disabled)
        write_raw(log, "\n", 1, 1);
}

void file_log_write(struct file_log *log, const char *line)
{
    if (!log || !line)
        return;
    lock(log);
    if (!log->disabled)
        append_line(log, line);
    unlock(log);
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
    if (fp == NULL)
        return -1;
    return fwrite(data, 1, len, fp) == len ? 0 : -1;
}

static void posix_flush(void *ctx)
{
    FILE *fp = (FILE *)ctx;
    if (fp == NULL)
        return;
    fflush(fp);
    fsync(fileno(fp));
}

/* The segment is full: close it, keep it as the older one (replacing the one before), start an empty current one. */
static int posix_roll(struct file_log *log)
{
    if (log->fp != NULL) {
        fclose((FILE *)log->fp);
        log->fp = NULL;
    }
    if (log->older_path[0] != '\0')
        (void)rename_replace(log->path, log->older_path);
    FILE *fp = fopen(log->path, "wb");
    if (fp == NULL)
        return -1;
    log->fp = fp;
    return 0;
}

static const struct file_log_sink posix_sink = { NULL, posix_write, posix_flush, NULL, NULL, posix_roll };

/* "<stem>.txt" -> "<stem>.<tag>.txt"; any other name -> "<name>.<tag>". 0 when it does not fit. */
static int derive_path(char *out, size_t capacity, const char *path, const char *tag)
{
    size_t length = strlen(path);
    int suffixed = length > 4 && strcmp(path + length - 4, ".txt") == 0;
    int written = suffixed ? snprintf(out, capacity, "%.*s.%s.txt", (int)(length - 4), path, tag)
                           : snprintf(out, capacity, "%s.%s", path, tag);
    return written > 0 && (size_t)written < capacity;
}

struct derived_paths {
    char older[SIMS2_FILE_LOG_PATH_BYTES];
    char prev[SIMS2_FILE_LOG_PATH_BYTES];
    char prev_older[SIMS2_FILE_LOG_PATH_BYTES];
};

static int derive_all(struct derived_paths *paths, const char *target)
{
    return derive_path(paths->older, sizeof paths->older, target, "old") &&
           derive_path(paths->prev, sizeof paths->prev, target, "prev") &&
           derive_path(paths->prev_older, sizeof paths->prev_older, target, "prev.old");
}

/* The previous run's pair becomes .prev; the pair before it goes. A run that never rolled leaves no older segment,
 * so the previous older segment must not survive as a leftover of an earlier run. */
static void rotate_previous_run(const char *target, const struct derived_paths *paths)
{
    (void)remove(paths->prev_older);
    (void)rename_replace(paths->older, paths->prev_older);
    (void)rename_replace(target, paths->prev);   /* libnx's rename keeps an existing .prev: rename_replace replaces it */
}

int file_log_open_posix_sized(struct file_log *log, const char *path, size_t segment_bytes)
{
    const char *target = path ? path : SIMS2_FILE_LOG_DEFAULT_PATH;
    struct derived_paths paths;
    if (!derive_all(&paths, target)) {
        file_log_init(log, NULL, 0);
        return -1;
    }
    rotate_previous_run(target, &paths);
    FILE *fp = fopen(target, "wb");
    if (!fp) {
        file_log_init(log, NULL, 0);
        return -1;
    }
    file_log_init(log, &posix_sink, segment_bytes);
    log->fp = fp;
    snprintf(log->path, sizeof log->path, "%s", target);
    snprintf(log->older_path, sizeof log->older_path, "%s", paths.older);
    return 0;
}

int file_log_open_posix(struct file_log *log, const char *path)
{
    return file_log_open_posix_sized(log, path, SIMS2_FILE_LOG_SEGMENT_BYTES);
}
