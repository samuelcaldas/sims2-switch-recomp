/* Optional game integrations are disabled for this one-frame probe. */
#include "s2r_internal.h"
#include "sims2_pie_timing.h"
#include "sims2_settings.h"
#include "sims2_window_search.h"
#include "hud.h"
#include "input.h"
#include "zip_files.h"
#include "rename_replace.h"

const s2_window_binding s2_base_window_binding;
s2_window_state s2_base_window_state;
const char *void_root_dir(void) { return ""; }
const char *void_data_dir(void) { return ""; }
char *void_path_to_host(const char *path) { (void)path; return NULL; }
uint8_t *s2_read_file(const char *path, size_t *size) { (void)path; *size = 0; return NULL; }
/* host.h maps void_rename_replace here on Switch; the game defines it in files.c, which this probe does not link. */
int void_switch_rename_replace(const char *from, const char *to) { return rename_replace(from, to); }
int s2_fps_limit(void) { return 0; }
int s2_render_scale(void) { return 100; }
int s2_ui_fsr(void) { return 0; }
int s2_render_aa(void) { return 0; }
int s2_render_msaa(void) { return 0; }
int s2_render_upscaler(void) { return 0; }
int s2_ui_drawing(void) { return 0; }
int s2_scene_painting(void) { return 0; }
uint32_t void_window_main(void) { return 0; }
int s2_ui_scaled_draw(void) { return 0; }
void s2_game_resolution(int *width, int *height) { *width = 64; *height = 64; }

void s2_physical_size(int *width, int *height)
{
    *width = ANativeWindow_getWidth(nwindowGetDefault());
    *height = ANativeWindow_getHeight(nwindowGetDefault());
}

void void_window_client_size(uint32_t window, int *width, int *height)
{
    (void)window;
    s2_game_resolution(width, height);
}

void void_input_screen_size(int *width, int *height) { s2_game_resolution(width, height); }
void s2_ui_device_reset(int dimensions_only) { (void)dimensions_only; }
void s2_load_present(uint64_t work_ns) { (void)work_ns; }
void s2_preview_frame_submitted(void) {}
int s2_touch_camera_projection(float projection[3]) { (void)projection; return 0; }
void s2_window_present(const s2_window_binding *binding, s2_window_state *state, unsigned frame)
{
    (void)binding; (void)state; (void)frame;
}

uint32_t void_hud_tag_for(const uint8_t *data, uint32_t size) { (void)data; (void)size; return 0; }
void void_hud_draw(uint32_t tags) { (void)tags; }
void void_hud_present(void) {}
void void_readcache_flush_all(void) {}
void void_registry_flush(void) {}
void void_log_flush(void) {}
void void_blocking_begin(void) {}
void void_blocking_end(void) {}
void void_crash_marker_present(void) {}
int void_machine_lend_urgent(void) { return 0; }
uint64_t void_lock_wait_ns(void) { return 0; }
/* d3d9_device.c samples it around the scene surface (0.5.2-dev); the audio runtime defines it, this probe does not link it. */
uint64_t void_audio_pause_state(void) { return 0; }
/* The Castaway startup hold of d3d9_device.c (0.5.2-dev) asks sims2_settings.c, which this probe does not link; with no Castaway
 * scene window there is no hold and no clear rectangle to widen, which is what the settings answer for a Legacy game too. */
int s2_ui_scene_clear_rect(uint32_t rect[4]) { (void)rect; return 0; }
uint32_t s2_ui_scene_startup_window(void) { return 0; }
void void_thunk_stats(uint32_t frames) { (void)frames; }
/* d3d9_device.c brackets present with S2_PIE_TIMING (QA input-to-present stamps, defined in script.c, which this probe
 * does not link). The flag stays clear here, so the stage hook is never reached. */
_Atomic int s2_pie_timing_enabled;
void s2_pie_timing_stage(const char *stage, uint32_t token) { (void)stage; (void)token; }
/* The Castaway-only UI shrink in d3d9_device.c reads the factor from sims2_settings.c; the probe draws at full size. */
double s2_ui_factor(void) { return 1.0; }

uint64_t void_monotonic_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

void void_perf_hint_start(int32_t game, int32_t render, int64_t target)
{
    (void)game; (void)render; (void)target;
}

void void_perf_hint_report(int64_t actual, int64_t target) { (void)actual; (void)target; }

void void_android_frame_presented(void) {}

void void_android_renderer_failed(const char *reason, int lost, int recorded)
{
    (void)lost; (void)recorded;
    void_log("SIMS2_SWITCH_GLES_FAIL renderer %s", reason);
}

int s2r_glslang_compile(int pixel, const char *source, uint32_t **words,
                        uint32_t *count, char *log, size_t capacity)
{
    (void)pixel; (void)source; (void)words; (void)count;
    snprintf(log, capacity, "Vulkan SPIR-V unavailable in Switch GLES probe");
    return 0;
}
