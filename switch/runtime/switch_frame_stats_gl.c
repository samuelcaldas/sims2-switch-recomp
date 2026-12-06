/* Optional GPU readback, on the render thread immediately before the window swap. */
#include "switch_frame_stats.h"
#include "svc_port.h"
#include <GLES3/gl3.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#define SAMPLE_WIDTH 64
#define SAMPLE_HEIGHT 36
static const uint64_t sample_frames[] = {30, 120, 600, 1800, 3600};
static int enabled;
static uint64_t presented, pending_frame;
static int pending_w, pending_h, pending_error;
static struct switch_frame_stats pending;

void switch_frame_stats_enable(int on) { enabled = on; }

static int frame_should_sample(uint64_t frame)
{
    for (size_t i = 0; i < sizeof(sample_frames) / sizeof(sample_frames[0]); ++i)
        if (sample_frames[i] == frame) return 1;
    return 0;
}

static void emit(const char *line)
{
    svcOutputDebugString(line, strlen(line));
    svc_port_emit_marker(line);
}

void switch_frame_stats_capture(int width, int height)
{
    if (!enabled || width <= 0 || height <= 0) return;
    uint64_t frame = presented + 1;
    if (!frame_should_sample(frame)) return;
    const int sw = width < SAMPLE_WIDTH ? width : SAMPLE_WIDTH;
    const int sh = height < SAMPLE_HEIGHT ? height : SAMPLE_HEIGHT;
    uint8_t pixels[SAMPLE_WIDTH * SAMPLE_HEIGHT * 4];
    GLint read_fbo, draw_fbo, texture, pack, alignment, row_length, skip_rows, skip_pixels, default_read;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLuint sample_fbo = 0, sample_texture = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &row_length);
    glGetIntegerv(GL_PACK_SKIP_ROWS, &skip_rows);
    glGetIntegerv(GL_PACK_SKIP_PIXELS, &skip_pixels);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glGetIntegerv(GL_READ_BUFFER, &default_read);
    glReadBuffer(GL_BACK);
    glGenTextures(1, &sample_texture);
    glBindTexture(GL_TEXTURE_2D, sample_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sw, sh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &sample_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sample_fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sample_texture, 0);
    pending_error = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
    if (!pending_error) {
        glBlitFramebuffer(0, 0, width, height, 0, 0, sw, sh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, sample_fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0);
        glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
        glReadPixels(0, 0, sw, sh, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        pending_error = glGetError() != GL_NO_ERROR;
        if (!pending_error) pending = switch_frame_stats_compute(pixels, (size_t)sw * sh);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer((GLenum)default_read);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw_fbo);
    glBindTexture(GL_TEXTURE_2D, (GLuint)texture);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pack);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, row_length);
    glPixelStorei(GL_PACK_SKIP_ROWS, skip_rows);
    glPixelStorei(GL_PACK_SKIP_PIXELS, skip_pixels);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glDeleteFramebuffers(1, &sample_fbo);
    glDeleteTextures(1, &sample_texture);
    pending_frame = frame; pending_w = width; pending_h = height;
}

void switch_frame_stats_presented(void)
{
    if (!enabled) return;
    ++presented;
    if (pending_frame != presented) return;
    char line[192];
    if (pending_error)
        snprintf(line, sizeof line, "SIMS2_SWITCH_FRAME_STATS frame=%llu error=gl", (unsigned long long)presented);
    else
        snprintf(line, sizeof line, "SIMS2_SWITCH_FRAME_STATS frame=%llu w=%d h=%d nonblack=%zu distinct=%zu hash=%016llx",
                 (unsigned long long)presented, pending_w, pending_h, pending.nonblack, pending.distinct,
                 (unsigned long long)pending.hash);
    emit(line);
    pending_frame = 0;
}
