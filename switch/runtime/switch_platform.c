/* Switch platform stubs: no Vulkan, no native window, no perf hints. Audio needs no stub thread:
 * audio.c compiled without VOID_ANDROID_APP already paces the FIFO with its null sink, driven by
 * the game's sound thread through void_audio_wait. Spike, not playable. */
#include <stdio.h>
#include "../../android/render/s2r_internal.h"
#include "host.h"
#include "switch_milestone.h"
#include <GLES3/gl3.h>

void *void_android_window_acquire(uint32_t *serial)
{
    *serial = 0;
    return NULL;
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

/* The renderer's GLES report seam (switch/render/platform_seams.h), routed into the log channel. */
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
