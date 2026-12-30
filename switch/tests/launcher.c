#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ini_parse.h"
#include "gfx_ini.h"
#include "gfx_presets.h"
#include "preflight.h"
#include "status_report.h"
#include "file_system_posix.h"

static const char *const graphics_order_a = "[handheld]\nshadows = high\ngraphics = low\n";
static const char *const graphics_order_b = "[handheld]\ngraphics = low\nshadows = high\n";
#define EVERY_GRAPHICS \
    "graphics = high\ntexture_detail = low\nobject_detail = medium\nshadows = high\neffects = low\n" \
    "lighting = medium\nreflections = on\nsnow = off\nobject_hiding = on\nui_opaque = off\nlive_pip = on\n" \
    "lot_imposters = off\nlot_occupants = on\nlot_skirt = 3\nanimation_sampling = low\n"
static const char every_keys_ini[] =
    "[game]\nedition = EP9\nlanguage = pt-BR\ndata = folder\ngraphics_live = true\n"
    "[handheld]\nrender_width = 1280\nrender_height = 720\nrender_scale = 75\nui_scale = 150\nfps_limit = 30\n"
    "upscaler = 1\naa = 1\nmsaa = 2\ncpu_clock = 0\ngpu_clock = 0\ntouch = true\nui_fsr = true\n"
    "adaptive_ui = true\nminimal_graphics = true\n" EVERY_GRAPHICS
    "[docked]\nrender_width = 1600\nrender_height = 900\nrender_scale = 67\nui_scale = 200\nfps_limit = 60\n"
    "upscaler = 1\naa = 0\nmsaa = 4\ncpu_clock = 0\ngpu_clock = 0\npointer = sticks\npointer_accel = 1.5\n"
    "ui_fsr = true\nadaptive_ui = false\nminimal_graphics = false\n" EVERY_GRAPHICS
    "[debug]\nlog = true\ninput_script = false\ntone = false\ncm_probe = false\nframe_stats = false\n"
    "audio = true\nasync_link = false\nframe_profile = false\nthread_profile = false\ncalib_marks = false\n"
    "graphics_flip = 20\n";

static void assert_gfx_equal(const struct gfx_values *left, const struct gfx_values *right)
{
    for (int i = 0; i < GFX_OPTION_COUNT; ++i) assert(left->value[i] == right->value[i]);
}

static void graphics_keys_parse_per_mode(void)
{
    struct launcher_config c; struct ini_diagnostics d; struct gfx_values h, dock;
    const char *ini = "[handheld]\ngraphics = low\nshadows = high\n[docked]\ngraphics = high\nreflections = off\n";
    assert(ini_parse(&c, &d, ini, strlen(ini)) == INI_OK && !d.unknown && !d.invalid && !d.duplicates);
    gfx_preset_values(GFX_PRESET_LOW, &h); h.value[GFX_SHADOWS] = 3;
    gfx_preset_values(GFX_PRESET_HIGH, &dock); dock.value[GFX_REFLECTIONS] = 0;
    assert_gfx_equal(&c.profiles[0].gfx, &h); assert_gfx_equal(&c.profiles[1].gfx, &dock);
}

static void key_order_does_not_matter(void)
{
    struct launcher_config a, b; struct ini_diagnostics d;
    assert(ini_parse(&a, &d, graphics_order_a, strlen(graphics_order_a)) == INI_OK);
    assert(ini_parse(&b, &d, graphics_order_b, strlen(graphics_order_b)) == INI_OK);
    assert_gfx_equal(&a.profiles[0].gfx, &b.profiles[0].gfx);
}

static void no_graphics_keys_requests_nothing(void)
{
    struct launcher_config c; struct ini_diagnostics d;
    assert(ini_parse(&c, &d, launcher_default_ini, strlen(launcher_default_ini)) == INI_OK);
    assert(c.graphics_live && !gfx_values_any(&c.profiles[0].gfx) && !gfx_values_any(&c.profiles[1].gfx));
    assert(ini_parse(&c, &d, "", 0) == INI_OK && c.graphics_live);
    assert(!gfx_values_any(&c.profiles[0].gfx) && !gfx_values_any(&c.profiles[1].gfx));
}

static void explicit_key_does_not_leak(void)
{
    struct launcher_config c; struct ini_diagnostics d;
    const char *ini = "[handheld]\nshadows = low\n";
    assert(ini_parse(&c, &d, ini, strlen(ini)) == INI_OK);
    assert(c.profiles[0].gfx.value[GFX_SHADOWS] == 1 && !gfx_values_any(&c.profiles[1].gfx));
}

static void case_and_empty_values(void)
{
    struct launcher_config c; struct ini_diagnostics d;
    const char *ini = "[handheld]\nGraphics = MEDIUM\nSHADOWS = Low\ngraphics =\nshadows = ultra\nobject_detail = low\nlot_skirt = 4\n";
    assert(ini_parse(&c, &d, ini, strlen(ini)) == INI_OK && d.invalid == 4);
    assert(c.profiles[0].gfx.value[GFX_SHADOWS] == 1 && c.profiles[0].gfx.value[GFX_EFFECTS] == 2);
}

static void duplicates_and_misplaced_keys(void)
{
    struct launcher_config c; struct ini_diagnostics d;
    const char *ini = "[handheld]\nShadows = low\nshadows = high\n[game]\nshadows = low\n[debug]\ngraphics = low\n";
    assert(ini_parse(&c, &d, ini, strlen(ini)) == INI_OK);
    assert(d.duplicates == 1 && d.unknown == 2 && !d.invalid && c.profiles[0].gfx.value[GFX_SHADOWS] == 3);
}

static void game_and_debug_keys(void)
{
    struct launcher_config c; struct ini_diagnostics d;
    const char *ini = "[game]\ngraphics_live = false\ngraphics_live = sometimes\n[debug]\ngraphics_flip = 20\n";
    assert(ini_parse(&c, &d, ini, strlen(ini)) == INI_OK && !c.graphics_live && c.graphics_flip == 20 && d.invalid == 1);
    ini = "[debug]\ngraphics_flip = 99999\n";
    assert(ini_parse(&c, &d, ini, strlen(ini)) == INI_OK && c.graphics_flip == 3600 && d.clamped == 1);
}

static void every_graphics_key_at_once(void)
{
    struct launcher_config c; struct ini_diagnostics d;
    assert(ini_parse(&c, &d, every_keys_ini, strlen(every_keys_ini)) == INI_OK);
    assert(!d.duplicates && !d.unknown && !d.invalid && !d.clamped);
    assert(gfx_values_any(&c.profiles[0].gfx) && gfx_values_any(&c.profiles[1].gfx));
}

static void graphics_tests(void)
{
    graphics_keys_parse_per_mode(); key_order_does_not_matter(); no_graphics_keys_requests_nothing();
    explicit_key_does_not_leak(); case_and_empty_values(); duplicates_and_misplaced_keys();
    game_and_debug_keys(); every_graphics_key_at_once();
}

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
    const char *debug_all = "[debug]\nlog = true\ninput_script = false\ntone = false\ncm_probe = false\nframe_stats = false\n"
        "audio = false\nasync_link = true\nframe_profile = true\nthread_profile = true\ncalib_marks = true\n";
    launcher_config_defaults(&config);
    assert(config.audio);
    assert(ini_parse(&config, &report, debug_all, strlen(debug_all)) == INI_OK && report.duplicates == 0);
    assert(report.unknown == 0 && !config.audio && config.async_link && config.frame_profile && config.thread_profile && config.calib_marks);
    launcher_config_defaults(&config);
    assert(!config.async_link && !config.frame_profile && !config.thread_profile && !config.calib_marks);   /* E5: the per-frame profile is opt-in too; R1: so is the per-thread one */
    const char *bad_profile = "[debug]\nframe_profile = sometimes\n";
    assert(ini_parse(&config, &report, bad_profile, strlen(bad_profile)) == INI_OK && report.invalid == 1 && !config.frame_profile);      /* E4: background program linkers are opt-in on Switch */
    const char *bad_threads = "[debug]\nthread_profile = sometimes\n";
    assert(ini_parse(&config, &report, bad_threads, strlen(bad_threads)) == INI_OK && report.invalid == 1 && !config.thread_profile);
    const char *bad_link = "[debug]\nasync_link = maybe\n";
    assert(ini_parse(&config, &report, bad_link, strlen(bad_link)) == INI_OK && report.invalid == 1 && !config.async_link);
    /* Android launcher parity: UI FSR 1, adaptive UI and minimal graphics per mode, every field of both modes
     * at once without collisions between the global keys or per-mode fields. */
    const char *parity = "[handheld]\nrender_width = 1280\nrender_height = 720\nrender_scale = 75\nui_scale = 150\n"
        "fps_limit = 30\nupscaler = 1\naa = 1\nmsaa = 2\ncpu_clock = 0\ngpu_clock = 0\ntouch = true\n"
        "ui_fsr = true\nadaptive_ui = true\nminimal_graphics = true\n"
        "[docked]\nrender_width = 1600\nrender_height = 900\nrender_scale = 67\nui_scale = 200\nfps_limit = 60\n"
        "upscaler = 1\naa = 0\nmsaa = 4\ncpu_clock = 0\ngpu_clock = 0\npointer = sticks\npointer_accel = 1.5\n"
        "ui_fsr = true\nadaptive_ui = false\nminimal_graphics = false\n";
    assert(ini_parse(&config, &report, parity, strlen(parity)) == INI_OK);
    assert(report.duplicates == 0 && report.unknown == 0 && report.invalid == 0 && report.clamped == 0);
    assert(config.profiles[0].ui_fsr && config.profiles[0].adaptive_ui && config.profiles[0].minimal_graphics);
    assert(config.profiles[1].ui_fsr && !config.profiles[1].adaptive_ui && !config.profiles[1].minimal_graphics);
    assert(config.profiles[1].render_width == 1600 && config.profiles[1].render_height == 900);
    struct mode_profile handheld = mode_profile_default(INPUT_MODE_HANDHELD);
    assert(!handheld.ui_fsr && !handheld.adaptive_ui && !handheld.minimal_graphics);
    assert(ini_parse(&config, &report, launcher_default_ini, strlen(launcher_default_ini)) == INI_OK);
    assert(report.unknown == 0 && report.invalid == 0 && report.duplicates == 0);
    const char *bad = "[game]\nlanguage = ../../test\nedition = Z:\\Test\n";
    assert(ini_parse(&config, &report, bad, strlen(bad)) == INI_OK && report.invalid == 2);
    assert(!strcmp(config.language, "system"));
    assert(ini_parse(&config, &report, "x\0y", 3) == INI_BINARY);
    assert(ini_parse(&config, &report, many, INI_FILE_LIMIT + 1) == INI_OVERSIZE);
}

/* 0.5.1-dev made two behaviours opt-in through PORT_OPTION_* variables that nothing on Switch exported: the
 * cubic audio kernel (linear is the Switch default, the owner's call 2026-12-11) and the Create-a-Sim pane
 * moves (on by default on Switch, with an off switch). Both are [game] keys; the launcher exports them. */
static void game_options(void)
{
    struct launcher_config config;
    struct ini_diagnostics report;
    launcher_config_defaults(&config);
    assert(!config.audio_cubic && config.cas_layout);
    assert(strstr(launcher_default_ini, "audio_cubic = false") && strstr(launcher_default_ini, "cas_layout = true"));
    const char *flipped = "[game]\naudio_cubic = true\ncas_layout = false\n";
    assert(ini_parse(&config, &report, flipped, strlen(flipped)) == INI_OK);
    assert(config.audio_cubic && !config.cas_layout);
    assert(report.unknown == 0 && report.invalid == 0 && report.duplicates == 0 && report.clamped == 0);
    const char *numbers = "[game]\naudio_cubic = 1\ncas_layout = 0\n";
    assert(ini_parse(&config, &report, numbers, strlen(numbers)) == INI_OK);
    assert(config.audio_cubic && !config.cas_layout && report.invalid == 0);
    const char *bad = "[game]\naudio_cubic = maybe\ncas_layout = 2\n";
    assert(ini_parse(&config, &report, bad, strlen(bad)) == INI_OK && report.invalid == 2);
    assert(!config.audio_cubic && config.cas_layout);    /* a bad value keeps the default */
    const char *twice = "[game]\naudio_cubic = true\naudio_cubic = false\ncas_layout = false\ncas_layout = true\n";
    assert(ini_parse(&config, &report, twice, strlen(twice)) == INI_OK && report.duplicates == 2);
    assert(!config.audio_cubic && config.cas_layout);    /* the last valid value wins */
    const char *elsewhere = "[debug]\naudio_cubic = true\n[handheld]\ncas_layout = false\n";
    assert(ini_parse(&config, &report, elsewhere, strlen(elsewhere)) == INI_OK && report.unknown == 2);
    assert(!config.audio_cubic && config.cas_layout);    /* only [game] has them */
}

/* Every key of every section in one file: no two keys may share a duplicate-detection id. */
static void every_key_at_once(void)
{
    struct launcher_config config;
    struct ini_diagnostics report;
    const char *all = "[game]\nedition = EP9\nlanguage = system\ndata = folder\naudio_cubic = true\ncas_layout = true\n"
        "[handheld]\nrender_width = 1280\nrender_height = 720\nrender_scale = 75\nui_scale = 150\n"
        "fps_limit = 30\nupscaler = 1\naa = 1\nmsaa = 2\ncpu_clock = 0\ngpu_clock = 0\ntouch = true\n"
        "ui_fsr = true\nadaptive_ui = true\nminimal_graphics = true\n"
        "[docked]\nrender_width = 1600\nrender_height = 900\nrender_scale = 67\nui_scale = 200\nfps_limit = 60\n"
        "upscaler = 1\naa = 0\nmsaa = 4\ncpu_clock = 0\ngpu_clock = 0\npointer = sticks\npointer_accel = 1.5\n"
        "ui_fsr = true\nadaptive_ui = false\nminimal_graphics = false\n"
        "[debug]\nlog = true\ninput_script = false\ntone = false\ncm_probe = false\nframe_stats = false\n"
        "audio = false\nasync_link = true\nframe_profile = true\nthread_profile = true\ncalib_marks = true\n";
    assert(ini_parse(&config, &report, all, strlen(all)) == INI_OK);
    assert(report.duplicates == 0 && report.unknown == 0 && report.invalid == 0 && report.clamped == 0);
    assert(config.audio_cubic && config.cas_layout);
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
    graphics_tests();
    parser();
    game_options();
    every_key_at_once();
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
