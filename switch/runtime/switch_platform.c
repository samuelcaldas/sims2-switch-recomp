/* Switch platform seams: the renderer's window is the default nwindow (one window for the whole run, so the
 * serial is constant), presents feed the first-present milestone, renderer failures stop with a reason.
 * No Vulkan, no perf hints. Audio needs no stub thread:
 * audio.c compiled without VOID_ANDROID_APP already paces the FIFO with its null sink, driven by
 * the game's sound thread through void_audio_wait. Spike, not playable. */
#include <stdio.h>
#include "../../android/render/s2r_internal.h"
#include "host.h"
#include "switch_milestone.h"
#include <switch.h>
#include <GLES3/gl3.h>

#define WINDOW_SERIAL 1u

void *void_android_window_acquire(uint32_t *serial)
{
    *serial = WINDOW_SERIAL;
    return nwindowGetDefault();
}

void *void_android_window_current(uint32_t *serial, int wait)
{
    (void)wait;
    return void_android_window_acquire(serial);
}

void void_android_window_ack(uint32_t serial)
{
    (void)serial;
}

void void_android_frame_presented(void)
{
    switch_milestone_first_present();
}

/* s2r_renderer_failed calls this, then _exit(1): the STOP line must come first. */
void void_android_renderer_failed(const char *reason, int device_lost, int recorded)
{
    (void)device_lost;
    (void)recorded;
    switch_milestone_stop("renderer-failed", reason);
}

void switch_gles_report(const char *line)
{
    void_log("%s", line);
}

static void report_string(const char *tag, GLenum selector)
{
    const char *value = (const char *)glGetString(selector);
    void_log("SIMS2_SWITCH_GLES_%s %s", tag, value ? value : "(unavailable)");
}

void switch_gles_report_context(void)
{
    report_string("GL_VERSION", GL_VERSION);
    report_string("GL_RENDERER", GL_RENDERER);
}

static int vulkan_unavailable(s2r_device *device)
{
    (void)device;
    s2r_fail_note("Vulkan is not built for Switch");
    return 0;
}

const s2r_backend s2r_vulkan_backend = { .init = vulkan_unavailable };

void s2r_set_vk_kind(int kind) { (void)kind; }
void s2r_set_vk_driver(int kind, const char *path) { (void)kind; (void)path; }
int s2r_vk_driver(void) { return S2R_VK_SYSTEM; }
int s2r_vk_active_driver(void) { return S2R_VK_SYSTEM; }

void void_perf_hint_start(int32_t game_tid, int32_t render_tid, int64_t target_ns)
{
    (void)game_tid;
    (void)render_tid;
    (void)target_ns;
}

void void_perf_hint_report(int64_t actual_ns, int64_t target_ns)
{
    (void)actual_ns;
    (void)target_ns;
}

void void_android_game_exited(int code)
{
    char text[16];
    snprintf(text, sizeof text, "%d", code);
    switch_milestone_stop("guest-exit", text);
}
