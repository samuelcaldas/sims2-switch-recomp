#ifndef SIMS2_SWITCH_FILE_LOG_H
#define SIMS2_SWITCH_FILE_LOG_H

#include <stddef.h>

/* The log is rolling: two segments of this size (the current one and the one before it), so a run never keeps
 * more than about 10 MiB and always keeps its newest lines. The previous run's pair is kept as .prev. */
#define SIMS2_FILE_LOG_SEGMENT_BYTES (5u * 1024u * 1024u)
#define SIMS2_FILE_LOG_DEFAULT_PATH "sdmc:/switch/sims2/sims2-log.txt"
#define SIMS2_FILE_LOG_PATH_BYTES 512u
#define SIMS2_FILE_LOG_HEADER_BYTES 256u

struct file_log;

struct file_log_sink {
    void *ctx;
    int (*write_fn)(void *ctx, const char *data, size_t len);
    void (*flush_fn)(void *ctx);
    void (*lock_fn)(void *ctx);
    void (*unlock_fn)(void *ctx);
    /* Called with the lock held when the current segment is full: keep it as the older segment (dropping the one
     * before) and start an empty current one. 0 on success. NULL: the sink cannot roll (the log truncates). */
    int (*roll_fn)(struct file_log *log);
};

struct file_log {
    const struct file_log_sink *sink;
    void *fp;
    void (*lock_fn)(void *ctx);
    void (*unlock_fn)(void *ctx);
    void *lock_ctx;
    size_t written;          /* bytes in the current segment */
    size_t segment_bytes;    /* the most one segment holds */
    unsigned rolls;          /* segments rolled so far */
    unsigned dropped_lines;  /* lines longer than a whole segment, never written */
    char path[SIMS2_FILE_LOG_PATH_BYTES];        /* current segment (POSIX files) */
    char older_path[SIMS2_FILE_LOG_PATH_BYTES];  /* older segment (POSIX files) */
    char header[SIMS2_FILE_LOG_HEADER_BYTES];    /* first line of every rolled segment; empty: no preamble */
    int disabled;
};

void file_log_init(struct file_log *log, const struct file_log_sink *sink, size_t segment_bytes);
void file_log_set_lock(struct file_log *log, void (*lock_fn)(void *), void (*unlock_fn)(void *), void *ctx);

/* The line every segment after a roll starts with (the build id: a rolled segment must still say which build wrote
 * it, because a crash report is symbolized against that build's link map), followed by a
 * "SIMS2_SWITCH_LOG_ROLL n=<rolls> dropped_lines=<count>" notice. Cut at the first newline and at
 * SIMS2_FILE_LOG_HEADER_BYTES - 1; NULL or empty clears it (a rolled segment then starts bare). */
void file_log_set_segment_header(struct file_log *log, const char *line);

void file_log_write(struct file_log *log, const char *line);
void file_log_close(struct file_log *log);

/* Open path on SDMC/POSIX as a rolling log of SIMS2_FILE_LOG_SEGMENT_BYTES segments: the previous run's
 * <name>.txt and <name>.old.txt become <name>.prev.txt and <name>.prev.old.txt (the pair before them is
 * deleted). 0 on ok, -1 on fail. */
int file_log_open_posix(struct file_log *log, const char *path);

/* The same with a chosen segment size (host checks use small ones). */
int file_log_open_posix_sized(struct file_log *log, const char *path, size_t segment_bytes);

#endif
