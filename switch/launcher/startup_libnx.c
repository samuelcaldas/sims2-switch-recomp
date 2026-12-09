#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>
#include "file_log.h"
#include "file_system_posix.h"
#include "startup_libnx.h"
#include "status_report.h"
#include "svc_port.h"

static struct file_log g_file_log;
static Mutex g_file_log_mutex;
static bool g_file_log_opened;

static void lock_file_log(void *ctx)
{
    mutexLock((Mutex *)ctx);
}

static void unlock_file_log(void *ctx)
{
    mutexUnlock((Mutex *)ctx);
}

static void mirror_marker(const char *line)
{
    file_log_write(&g_file_log, line);
}

void launcher_open_file_log(bool enabled)
{
    if (!enabled || g_file_log_opened)
        return;
    struct stat status;
    if (stat(LAUNCHER_ROOT, &status) != 0)
        mkdir(LAUNCHER_ROOT, 0777);
    if (file_log_open_posix(&g_file_log, SIMS2_FILE_LOG_DEFAULT_PATH) == 0) {
        mutexInit(&g_file_log_mutex);
        file_log_set_lock(&g_file_log, lock_file_log, unlock_file_log, &g_file_log_mutex);
        svc_port_set_marker_sink(mirror_marker);
        g_file_log_opened = true;
    }
}

void launcher_log_line(const char *line)
{
    if (g_file_log_opened && line != NULL)
        file_log_write(&g_file_log, line);
}

void launcher_log_set_segment_header(const char *line)
{
    if (g_file_log_opened)
        file_log_set_segment_header(&g_file_log, line);
}

void launcher_close_file_log(void)
{
    if (g_file_log_opened) {
        file_log_close(&g_file_log);
        g_file_log_opened = false;
    }
}

static void emit(const char *line)
{
    svcOutputDebugString(line, strlen(line));
    if (strncmp(line, "SIMS2_SWITCH_", 13) == 0)
        file_log_write(&g_file_log, line);
}

static const char *read_status(enum file_status status)
{
    static const char *const names[] = {"ok", "missing", "too-large", "exists", "io-error", "bad-argument"};
    return status >= FILE_OK && status <= FILE_BAD_ARGUMENT ? names[status] : "unknown";
}

static const char *content_status(const struct launcher_preflight *result)
{
    if (result->ini_file != FILE_OK) return "not-read";
    return result->ini_content == INI_BINARY ? "binary" : result->ini_content == INI_OVERSIZE ? "oversize" : "ok";
}

static void report_configuration(const struct launcher_preflight *result)
{
    char line[192];
    const struct ini_diagnostics *info = &result->diagnostics;
    const char *source = result->ini_file == FILE_OK && result->ini_content == INI_OK ? "file" : "defaults";
    const char *write = result->ini_file != FILE_NOT_FOUND ? "not-attempted" : read_status(result->default_write);
    snprintf(line, sizeof line,
             "SIMS2_SWITCH_INI source=%s read=%s content=%s defaults_written=%u write=%s unknown=%u invalid=%u clamped=%u duplicates=%u",
             source, read_status(result->ini_file), content_status(result), result->defaults_written, write,
             info->unknown, info->invalid, info->clamped, info->duplicates);
    emit(line);
}

static void show_failure(const char *text)
{
    consoleInit(NULL);
    fputs(text, stdout);
    uint64_t end = armGetSystemTick() + armNsToTicks(2000000000);
    while (appletMainLoop() && armGetSystemTick() < end) {
        consoleUpdate(NULL);
        svcSleepThread(16000000);
    }
    consoleExit(NULL);
}

static bool startup_failed(const struct file_system *files, const struct launcher_preflight *result)
{
    char text[LAUNCHER_STATUS_CAPACITY], saved[LAUNCHER_STATUS_CAPACITY], line[96];
    size_t size = launcher_status_report(result, text, sizeof text), stored = 0;
    enum file_status status = launcher_write_status(files, text, size);
    bool readback = status == FILE_OK &&
        files->read_file(files->user, LAUNCHER_STATUS_FILE, saved, sizeof saved, &stored) == FILE_OK &&
        stored == size && !memcmp(text, saved, size);
    snprintf(line, sizeof line, "SIMS2_SWITCH_STATUS write=%u readback=%u bytes=%zu", status, readback, stored);
    emit(line);
    if (size) {
        emit(text);
        show_failure(text);
    }
    emit("SIMS2_SWITCH_STARTUP_BLOCKED");
    return false;
}

bool launcher_startup(struct launcher_config *config)
{
    struct file_system_posix posix;
    struct launcher_preflight result;
    if (!file_system_posix_init(&posix, LAUNCHER_ROOT))
        return false;
    struct stat status;
    if (stat(LAUNCHER_ROOT, &status) != 0)
        mkdir(LAUNCHER_ROOT, 0777);
    struct file_system files = file_system_posix_table(&posix);
    bool ready = launcher_prepare(&files, LAUNCHER_GAME_ROOT, LAUNCHER_GAME_ARCHIVE,
                                 LAUNCHER_GAME_INDEX, &result);
    launcher_open_file_log(result.config.log);
    report_configuration(&result);
    if (!ready) {
        bool ok = startup_failed(&files, &result);
        launcher_close_file_log();
        return ok;
    }
    *config = result.config;
    return true;
}
