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

int main(void) {
    struct fake_fs fs = {0};
    struct file_log_sink sink = { &fs, fake_write, fake_flush, NULL, NULL };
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
    return 0;
}
"""


def main():
    if not SRC.is_file():
        print(f"FAIL: missing {SRC}", file=sys.stderr)
        return 1
    check_svc_logs_are_mirrored()
    check_m3_emit_debug_line_writes_file_log()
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
