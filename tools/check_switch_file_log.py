"""Host TDD checks for switch/launcher/file_log.c."""
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SRC = REPO / "switch" / "launcher" / "file_log.c"
INC = REPO / "switch" / "launcher"
PORT = REPO / "switch" / "platform" / "svc_port_libnx.c"
M3_MAIN = REPO / "switch" / "m3" / "src" / "main.c"


def check_m3_emit_debug_line_writes_file_log():
    source = M3_MAIN.read_text(encoding="utf-8")
    start = source.index("static void emit_debug_line(")
    end = source.index("\n}", start) + 2
    body = source[start:end]
    if "launcher_log_line(" not in body:
        raise SystemExit("FAIL: switch/m3/src/main.c emit_debug_line does not write to launcher_log_line")
    if "svc_port_libnx_set_log(emit_debug_line)" in source:
        raise SystemExit("FAIL: svc_port_libnx_set_log(emit_debug_line) would duplicate SVC_FAIL in file_log")
    if "launcher_open_file_log(" not in source:
        raise SystemExit("FAIL: switch/m3/src/main.c does not open file_log before emitting startup markers")


def check_build_line_is_the_segment_header():
    """A rolled segment must carry the build id: the M3 start-up gives the BUILD line to the launcher log."""
    source = M3_MAIN.read_text(encoding="utf-8")
    emitted = source.index("emit_debug_line(build_line);")
    if "launcher_log_set_segment_header(build_line);" not in source[emitted:emitted + 200]:
        raise SystemExit("FAIL: switch/m3/src/main.c does not set the BUILD line as the log segment header")
    launcher = (INC / "startup_libnx.c").read_text(encoding="utf-8")
    declaration = (INC / "startup_libnx.h").read_text(encoding="utf-8")
    if "void launcher_log_set_segment_header(const char *line)" not in declaration + launcher:
        raise SystemExit("FAIL: launcher_log_set_segment_header is not declared and defined in startup_libnx")
    if "file_log_set_segment_header(&g_file_log" not in launcher:
        raise SystemExit("FAIL: launcher_log_set_segment_header does not reach file_log_set_segment_header")


def check_svc_logs_are_mirrored():
    source = PORT.read_text(encoding="utf-8")
    start = source.index("static void log_message(")
    end = source.index("\nstatic int fail_with_log", start)
    if "svc_port_emit_marker(line);" not in source[start:end]:
        raise SystemExit("svc_port log messages are not mirrored to the marker/file-log sink")

TEST_HARNESS = r"""
#include "file_log.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

struct fake_fs {
    char buf[1024 * 1024 + 4096];
    size_t len;
    int flushes;
    int fail_writes;
};

static int fake_write(void *ctx, const char *data, size_t len) {
    struct fake_fs *fs = (struct fake_fs *)ctx;
    if (fs->fail_writes) return -1;
    if (fs->len + len > sizeof(fs->buf)) return -1;
    memcpy(fs->buf + fs->len, data, len);
    fs->len += len;
    return 0;
}

static void fake_flush(void *ctx) {
    struct fake_fs *fs = (struct fake_fs *)ctx;
    fs->flushes++;
}

static int g_locks = 0;
static int g_unlocks = 0;
static void fake_lock(void *ctx) { (void)ctx; g_locks++; }
static void fake_unlock(void *ctx) { (void)ctx; g_unlocks++; }

/* A sink that can roll: the full segment becomes "older" (replacing the previous older one), current starts empty. */
struct rolling_fs {
    char current[4097];
    size_t current_length;
    char older[4097];
    size_t older_length;
    int rolls;
    int fail_roll;
};

static int rolling_write(void *ctx, const char *data, size_t len) {
    struct rolling_fs *fs = (struct rolling_fs *)ctx;
    if (fs->current_length + len > sizeof(fs->current) - 1) return -1;
    memcpy(fs->current + fs->current_length, data, len);
    fs->current_length += len;
    fs->current[fs->current_length] = '\0';
    return 0;
}

static int rolling_roll(struct file_log *log) {
    struct rolling_fs *fs = (struct rolling_fs *)log->sink->ctx;
    if (fs->fail_roll) return -1;
    memcpy(fs->older, fs->current, fs->current_length + 1);
    fs->older_length = fs->current_length;
    fs->current_length = 0;
    fs->current[0] = '\0';
    fs->rolls++;
    return 0;
}

static void write_numbered_lines(struct file_log *log, const char *prefix, int count) {
    char line[48];
    for (int index = 0; index < count; index++) {
        snprintf(line, sizeof line, "%s%02d", prefix, index);
        file_log_write(log, line);
    }
}

/* 30 lines of 8 bytes into 100-byte segments: the oldest lines go, the newest stay, nothing says TRUNCATED. */
static void test_rolling_keeps_the_newest_lines(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    file_log_init(&log, &sink, 100);
    write_numbered_lines(&log, "LINE_", 30);
    assert(fs.rolls == 2 && log.rolls == 2);
    assert(fs.current_length <= 100 && fs.older_length <= 100);
    assert(strstr(fs.current, "LINE_29\n") != NULL);
    assert(strstr(fs.older, "LINE_12\n") != NULL && strstr(fs.older, "LINE_23\n") != NULL);
    assert(strstr(fs.current, "LINE_00") == NULL && strstr(fs.older, "LINE_00") == NULL);
    assert(strstr(fs.current, "LOG TRUNCATED") == NULL && strstr(fs.older, "LOG TRUNCATED") == NULL);
    assert(!log.disabled);
}

/* A line that can never fit in one segment is counted and dropped; it does not roll and does not stop the log. */
static void test_line_longer_than_the_segment_is_dropped(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    file_log_init(&log, &sink, 16);
    file_log_write(&log, "THIS_LINE_IS_FAR_TOO_LONG_FOR_ONE_SEGMENT");
    file_log_write(&log, "OK");
    assert(strstr(fs.current, "OK\n") != NULL && strstr(fs.current, "TOO_LONG") == NULL);
    assert(fs.rolls == 0 && log.dropped_lines == 1 && !log.disabled);
}

/* When the sink cannot roll (error), the old behavior stands: LOG TRUNCATED once, then silence. */
static void test_failed_roll_falls_back_to_truncation(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 1};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    file_log_init(&log, &sink, 32);
    file_log_write(&log, "FIRST_LINE_0123456789");
    file_log_write(&log, "SECOND_LINE_0123456789");
    file_log_write(&log, "THIRD");
    assert(strstr(fs.current, "LOG TRUNCATED\n") != NULL && strstr(fs.current, "THIRD") == NULL);
    assert(log.disabled && fs.rolls == 0);
}

/* Lock and unlock stay balanced when a write rolls. */
static void test_lock_is_balanced_across_a_roll(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    g_locks = 0; g_unlocks = 0;
    file_log_init(&log, &sink, 32);
    file_log_set_lock(&log, fake_lock, fake_unlock, NULL);
    write_numbered_lines(&log, "BALANCED_LINE_", 5);
    assert(fs.rolls >= 2 && g_locks == 5 && g_unlocks == 5);
}

/* A rolled segment must still say which build wrote it (the older segment, the BUILD line and the roll are the only
 * way to pair a crash with its link map): with a header set, every segment after a roll starts with it and then a
 * SIMS2_SWITCH_LOG_ROLL notice; the first segment does not repeat it (the application wrote it first). */
static void test_rolled_segments_start_with_the_header_and_a_roll_notice(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    char notice[160];
    const char *header = "SIMS2_SWITCH_BUILD sha=abc dirty=0 built=x kind=m3";
    file_log_init(&log, &sink, 300);
    file_log_set_segment_header(&log, header);
    write_numbered_lines(&log, "LINE_", 80);
    assert(log.rolls >= 2 && !log.disabled);
    assert(strncmp(fs.current, header, strlen(header)) == 0 && strncmp(fs.older, header, strlen(header)) == 0);
    snprintf(notice, sizeof notice, "%s\nSIMS2_SWITCH_LOG_ROLL n=%u dropped_lines=0\n", header, log.rolls);
    assert(strncmp(fs.current, notice, strlen(notice)) == 0);
    assert(fs.current_length <= 300 && fs.older_length <= 300 && strstr(fs.current, "LINE_79\n") != NULL);
}

/* Without a header nothing is added to a rolled segment: the numbers of the plain rolling tests stand. */
static void test_no_header_means_no_preamble(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    file_log_init(&log, &sink, 100);
    write_numbered_lines(&log, "LINE_", 30);
    assert(strstr(fs.current, "SIMS2_SWITCH_LOG_ROLL") == NULL && strstr(fs.older, "SIMS2_SWITCH_LOG_ROLL") == NULL);
}

/* The preamble takes room from every rolled segment: a line that could not fit after it is dropped and counted
 * instead of rolling (a roll per line would erase the older segment for nothing). */
static void test_line_that_cannot_fit_after_the_preamble_is_dropped_without_rolling(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    file_log_init(&log, &sink, 200);
    file_log_set_segment_header(&log, "SIMS2_SWITCH_BUILD sha=abc dirty=0 built=x kind=m3");
    file_log_write(&log, "A_LINE_OF_EIGHTY_BYTES_0123456789_0123456789_0123456789_0123456789_0123456789_01234567");
    file_log_write(&log, "SHORT");
    assert(fs.rolls == 0 && log.dropped_lines == 1 && strstr(fs.current, "SHORT\n") != NULL);
}

/* The header is one line: it ends at the first newline and never overflows its buffer. */
static void test_header_is_one_line_and_bounded(void) {
    struct rolling_fs fs = {{0}, 0, {0}, 0, 0, 0};
    struct file_log_sink sink = { &fs, rolling_write, fake_flush, NULL, NULL, rolling_roll };
    struct file_log log;
    char huge[1024];
    file_log_init(&log, &sink, 100);
    file_log_set_segment_header(&log, "FIRST\nSECOND");
    assert(strcmp(log.header, "FIRST") == 0);
    memset(huge, 'x', sizeof huge - 1);
    huge[sizeof huge - 1] = '\0';
    file_log_set_segment_header(&log, huge);
    assert(strlen(log.header) == SIMS2_FILE_LOG_HEADER_BYTES - 1);
    file_log_set_segment_header(&log, NULL);
    assert(log.header[0] == '\0');
}

static char *read_in(const char *dir, const char *name) {
    char full[300];
    snprintf(full, sizeof full, "%s/%s", dir, name);
    FILE *fp = fopen(full, "rb");
    if (!fp) return NULL;
    char *text = calloc(1, 8192);
    size_t got = fread(text, 1, 8191, fp);
    text[got] = '\0';
    fclose(fp);
    return text;
}

static void remove_in(const char *dir, const char *name) {
    char full[300];
    snprintf(full, sizeof full, "%s/%s", dir, name);
    remove(full);
}

/* Real files: a run that rolls keeps <log>.txt and <log>.old.txt; the next launch moves both to .prev.txt and
 * .prev.old.txt; a run that never rolled must not leave the run before it as the previous older segment. */
static void test_posix_rolling_and_launch_rotation(void) {
    char dir[] = "/tmp/sims2_roll_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char path[300];
    snprintf(path, sizeof path, "%s/sims2-log.txt", dir);
    struct file_log log;

    assert(file_log_open_posix_sized(&log, path, 256) == 0);
    write_numbered_lines(&log, "RUN1_LINE_", 40);
    file_log_close(&log);
    char *current = read_in(dir, "sims2-log.txt");
    char *older = read_in(dir, "sims2-log.old.txt");
    assert(current != NULL && older != NULL && strlen(current) <= 256 && strlen(older) <= 256);
    assert(strstr(current, "RUN1_LINE_39\n") != NULL && strstr(older, "RUN1_LINE_37\n") != NULL);
    assert(strstr(current, "RUN1_LINE_00") == NULL && strstr(older, "RUN1_LINE_00") == NULL);

    assert(file_log_open_posix_sized(&log, path, 256) == 0);
    file_log_write(&log, "RUN2_ONLY_LINE");
    file_log_close(&log);
    char *prev = read_in(dir, "sims2-log.prev.txt");
    char *prev_old = read_in(dir, "sims2-log.prev.old.txt");
    assert(prev != NULL && strcmp(prev, current) == 0);
    assert(prev_old != NULL && strcmp(prev_old, older) == 0);
    assert(read_in(dir, "sims2-log.old.txt") == NULL);

    assert(file_log_open_posix_sized(&log, path, 256) == 0);
    file_log_close(&log);
    char *prev_two = read_in(dir, "sims2-log.prev.txt");
    assert(prev_two != NULL && strstr(prev_two, "RUN2_ONLY_LINE\n") != NULL);
    assert(read_in(dir, "sims2-log.prev.old.txt") == NULL);

    remove_in(dir, "sims2-log.txt");
    remove_in(dir, "sims2-log.prev.txt");
    assert(rmdir(dir) == 0);
}

int main(void) {
    struct fake_fs fs = {0};
    struct file_log_sink sink = { &fs, fake_write, fake_flush, NULL, NULL, NULL };
    struct file_log log;

    /* 0 lines */
    file_log_init(&log, &sink, 1024 * 1024);
    file_log_close(&log);
    assert(fs.len == 0);

    /* 1 line */
    memset(&fs, 0, sizeof(fs));
    file_log_init(&log, &sink, 1024 * 1024);
    file_log_write(&log, "SIMS2_SWITCH_BOOT_OK");
    assert(fs.flushes == 1);
    assert(strstr(fs.buf, "SIMS2_SWITCH_BOOT_OK\n") != NULL);

    /* Many lines up to limit -> LOG TRUNCATED */
    memset(&fs, 0, sizeof(fs));
    file_log_init(&log, &sink, 64);
    file_log_write(&log, "SIMS2_SWITCH_LINE_ONE_0123456789");
    file_log_write(&log, "SIMS2_SWITCH_LINE_TWO_0123456789_OVERFLOW");
    file_log_write(&log, "SIMS2_SWITCH_SHOULD_NOT_APPEAR");
    assert(strstr(fs.buf, "LOG TRUNCATED\n") != NULL);
    assert(strstr(fs.buf, "SHOULD_NOT_APPEAR") == NULL);

    /* Write failure -> never aborts, disables further writes */
    memset(&fs, 0, sizeof(fs));
    fs.fail_writes = 1;
    file_log_init(&log, &sink, 1024);
    file_log_write(&log, "SIMS2_SWITCH_FAIL");
    assert(fs.len == 0);

    /* POSIX open, rotate prev, and close closes FILE* */
    remove("/tmp/test_sims2_log.txt");
    remove("/tmp/test_sims2_log.prev.txt");
    assert(file_log_open_posix(&log, "/tmp/test_sims2_log.txt") == 0);
    file_log_write(&log, "SIMS2_SWITCH_FIRST_RUN");
    file_log_close(&log);
    assert(log.fp == NULL);

    assert(file_log_open_posix(&log, "/tmp/test_sims2_log.txt") == 0);
    file_log_write(&log, "SIMS2_SWITCH_SECOND_RUN");
    file_log_close(&log);
    FILE *prev = fopen("/tmp/test_sims2_log.prev.txt", "rb");
    assert(prev != NULL);
    char prev_buf[64] = {0};
    fread(prev_buf, 1, sizeof(prev_buf) - 1, prev);
    fclose(prev);
    assert(strstr(prev_buf, "SIMS2_SWITCH_FIRST_RUN") != NULL);
    remove("/tmp/test_sims2_log.txt");
    remove("/tmp/test_sims2_log.prev.txt");

    /* Balanced lock/unlock across normal, truncated, and write-failure writes */
    memset(&fs, 0, sizeof(fs));
    g_locks = 0; g_unlocks = 0;
    file_log_init(&log, &sink, 32);
    file_log_set_lock(&log, fake_lock, fake_unlock, NULL);
    file_log_write(&log, "SIMS2_SWITCH_OK");
    file_log_write(&log, "SIMS2_SWITCH_TRUNCATE_ME_NOW_123456789");
    fs.fail_writes = 1;
    file_log_write(&log, "SIMS2_SWITCH_FAIL");
    assert(g_locks == 3 && g_unlocks == 3);

    test_rolling_keeps_the_newest_lines();
    test_line_longer_than_the_segment_is_dropped();
    test_failed_roll_falls_back_to_truncation();
    test_lock_is_balanced_across_a_roll();
    test_rolled_segments_start_with_the_header_and_a_roll_notice();
    test_no_header_means_no_preamble();
    test_line_that_cannot_fit_after_the_preamble_is_dropped_without_rolling();
    test_header_is_one_line_and_bounded();
    test_posix_rolling_and_launch_rotation();
    return 0;
}
"""


def main():
    if not SRC.is_file():
        print(f"FAIL: missing {SRC}", file=sys.stderr)
        return 1
    check_svc_logs_are_mirrored()
    check_m3_emit_debug_line_writes_file_log()
    check_build_line_is_the_segment_header()
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        harness = tmp_path / "test_file_log.c"
        exe = tmp_path / "test_file_log"
        harness.write_text(TEST_HARNESS, encoding="utf-8")
        proc = subprocess.run(
            ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
             f"-I{INC}", str(SRC), str(harness), "-o", str(exe)],
            capture_output=True, text=True,
        )
        if proc.returncode != 0:
            print(proc.stderr, file=sys.stderr)
            return proc.returncode
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        if run.returncode != 0:
            print(run.stderr, file=sys.stderr)
            return run.returncode
    print("switch file_log checks OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
