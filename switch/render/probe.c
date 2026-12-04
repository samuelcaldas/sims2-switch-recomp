#include "platform_seams.h"
#include <GLES3/gl31.h>
#include <stdio.h>
#include <string.h>

void switch_gles_report(const char *line)
{
    svcOutputDebugString(line, strlen(line));
}

static void report_value(const char *tag, GLenum selector)
{
    char line[256];
    const char *value = (const char *)glGetString(selector);
    snprintf(line, sizeof line, "SIMS2_SWITCH_GLES_%s %s", tag,
             value ? value : "(unavailable)");
    switch_gles_report(line);
}

static void report_extensions(void)
{
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint index = 0; index < count; ++index) {
        char line[256];
        const char *name = (const char *)glGetStringi(GL_EXTENSIONS, index);
        if (!name)
            continue;
        snprintf(line, sizeof line, "SIMS2_SWITCH_GLES_GL_EXTENSIONS %s", name);
        switch_gles_report(line);
    }
}

static void report_formats(void)
{
    static const GLenum formats[] = {0x83f1, 0x83f2, 0x83f3, 0x93b0};
    static const char *names[] = {"BC1", "BC2", "BC3", "ASTC_4x4"};
    static const unsigned char block[16];
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    for (unsigned index = 0; index < sizeof formats / sizeof formats[0]; ++index) {
        char line[100];
        glCompressedTexImage2D(GL_TEXTURE_2D, 0, formats[index], 4, 4, 0,
                               index == 0 ? 8 : 16, block);
        snprintf(line, sizeof line, "SIMS2_SWITCH_GLES_FORMAT %s upload=0x%04x",
                 names[index], glGetError());
        switch_gles_report(line);
    }
    glDeleteTextures(1, &texture);
}

static void report_depth(void)
{
    static const GLenum formats[] = {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT24,
                                     GL_DEPTH24_STENCIL8, GL_DEPTH_COMPONENT32F};
    static const char *names[] = {"D16", "D24", "D24S8", "D32F"};
    GLuint texture;
    for (unsigned index = 0; index < sizeof formats / sizeof formats[0]; ++index) {
        char line[100];
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexStorage2D(GL_TEXTURE_2D, 1, formats[index], 4, 4);
        snprintf(line, sizeof line, "SIMS2_SWITCH_GLES_FORMAT %s storage=0x%04x",
                 names[index], glGetError());
        switch_gles_report(line);
        glDeleteTextures(1, &texture);
    }
}

void switch_gles_report_context(void)
{
    report_value("GL_VERSION", GL_VERSION);
    report_value("GL_RENDERER", GL_RENDERER);
    report_extensions();
    report_formats();
    report_depth();
}
