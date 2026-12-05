#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ini_parse.h"
#include "preflight.h"
#include "status_report.h"
#include "file_system_posix.h"

static void parser(void)
{
    struct launcher_config config;
    struct ini_diagnostics report;
    const char *many = "\xef\xbb\xbf; comment\r\n[game]\r\n edition = EP9\r\n data = zip\r\n"
        "language = pt-BR\r\n[handheld]\r\n ui_scale = 999\r\n ui_scale = 110\r\n touch = false\r\n"
        "[docked]\r\n pointer_accel = 99.5\r\n pointer = gyro\r\n"
        "[debug]\r\n input_script = true\r\n bogus = ../etc\r\n";
    assert(ini_parse(&config, &report, " \r\n", 3) == INI_OK);
    assert(!config.frame_stats);
    const char *frames = "[debug]\nframe_stats = true\n";
    assert(ini_parse(&config, &report, frames, strlen(frames)) == INI_OK);
    assert(config.frame_stats && report.unknown == 0 && report.invalid == 0);
    const char *bad_frame = "[debug]\nframe_stats = bad\n";
    assert(ini_parse(&config, &report, bad_frame, strlen(bad_frame)) == INI_OK);
    assert(!config.frame_stats && report.invalid == 1);
    assert(config.data == LAUNCHER_FOLDER && config.profiles[0].fps_limit == 30);
    assert(ini_parse(&config, &report, many, strlen(many)) == INI_OK);
    assert(config.data == LAUNCHER_ZIP && !strcmp(config.language, "pt-BR"));
    assert(config.profiles[0].ui_scale == 110 && !config.profiles[0].touch);
    assert(config.profiles[1].pointer_acceleration == 300 && config.input_script);
    assert(report.invalid == 1 && report.unknown == 1 && report.clamped == 2 && report.duplicates == 1);
    const char *debug_all = "[debug]\nlog = true\ninput_script = false\ntone = false\ncm_probe = false\nframe_stats = false\n";
    assert(ini_parse(&config, &report, debug_all, strlen(debug_all)) == INI_OK && report.duplicates == 0);
    const char *bad = "[game]\nlanguage = ../../test\nedition = Z:\\Test\n";
    assert(ini_parse(&config, &report, bad, strlen(bad)) == INI_OK && report.invalid == 2);
    assert(!strcmp(config.language, "system"));
    assert(ini_parse(&config, &report, "x\0y", 3) == INI_BINARY);
    assert(ini_parse(&config, &report, many, INI_FILE_LIMIT + 1) == INI_OVERSIZE);
}

static void limits(void)
{
    struct launcher_config config;
    struct ini_diagnostics report;
    char bounds[INI_FILE_LIMIT];
    memset(bounds, ';', sizeof bounds);
    for (size_t i = INI_LINE_LIMIT; i < sizeof bounds; i += INI_LINE_LIMIT + 1)
        bounds[i] = '\n';
    assert(ini_parse(&config, &report, bounds, sizeof bounds) == INI_OK);
    assert(report.invalid == 0);
    bounds[INI_LINE_LIMIT] = ';';
    assert(ini_parse(&config, &report, bounds, sizeof bounds) == INI_OK && report.invalid == 1);
}

static void loose_files(const struct file_system *files, const char *root,
                        const char *archive, const char *index)
{
    const char *exe = legacy_requirements[0].path;
    const char *dll = legacy_requirements[1].path;
    enum launcher_file_status result[LEGACY_FILE_COUNT];
    assert(files->make_directories(files->user, "EP9/TSBin") == FILE_OK);
    assert(files->write_atomic(files->user, exe, "", 0) == FILE_OK);
    assert(files->write_atomic(files->user, dll, "wrong", 5) == FILE_OK);
    assert(!launcher_validate_legacy(root, NULL, NULL, result));
    assert(result[0] == LAUNCHER_FILE_EMPTY && result[1] == LAUNCHER_FILE_HASH);
    assert(!launcher_validate_legacy(root, archive, index, result));
    assert(result[0] == LAUNCHER_FILE_EMPTY && result[1] == LAUNCHER_FILE_HASH);
}

static void validation(const char *root, const char *archive, const char *index)
{
    enum launcher_file_status files[LEGACY_FILE_COUNT];
    assert(!launcher_validate_legacy(root, archive, index, files));
    assert(files[0] == LAUNCHER_FILE_HASH && files[1] == LAUNCHER_FILE_MISSING);
    assert(!launcher_validate_legacy(root, index, index, files));
    assert(files[0] == LAUNCHER_FILE_IO && files[1] == LAUNCHER_FILE_IO);
    assert(!launcher_validate_legacy(root, archive, NULL, files));
    assert(files[0] == LAUNCHER_ARCHIVE_MISSING && files[1] == LAUNCHER_ARCHIVE_MISSING);
}

int main(int argc, char **argv)
{
    parser();
    limits();
    assert(argc == 4);
    validation(argv[1], argv[2], argv[3]);
    struct file_system_posix posix;
    assert(file_system_posix_init(&posix, argv[1]));
    struct file_system files = file_system_posix_table(&posix);
    struct launcher_preflight result;
    assert(!launcher_prepare(&files, argv[1], NULL, NULL, &result));
    assert(result.defaults_written && result.files[0] == LAUNCHER_FILE_MISSING);
    char text[LAUNCHER_STATUS_CAPACITY], saved[LAUNCHER_STATUS_CAPACITY];
    size_t size = launcher_status_report(&result, text, sizeof text);
    assert(size && strstr(text, "Sims2EP9.exe") && strstr(text, "ijl15.dll"));
    assert(strstr(text, "Inicialização bloqueada"));
    assert(launcher_write_status(&files, text, size) == FILE_OK);
    size_t bytes;
    assert(files.read_file(files.user, LAUNCHER_STATUS_FILE, saved, sizeof saved, &bytes) == FILE_OK);
    assert(bytes == size && !memcmp(text, saved, size));
    assert(!launcher_prepare(&files, argv[1], NULL, NULL, &result) && !result.defaults_written);
    loose_files(&files, argv[1], argv[2], argv[3]);
    return 0;
}
