#include "s2r_internal.h"
#include "pixels.h"

enum { scene_size = 64, vertex_format = 0x104 };
enum {
    device_present = 17, device_create_texture = 23, device_create_vertex_buffer = 26,
    device_begin_scene = 41, device_end_scene = 42, device_clear = 43,
    device_set_render_state = 57, device_set_texture = 65, device_set_sampler_state = 69,
    device_draw_primitive = 81, device_set_fvf = 89, device_set_stream = 100,
    texture_lock = 19, texture_unlock = 20, buffer_lock = 11, buffer_unlock = 12,
};

static uint32_t method(uint32_t object, unsigned slot, const uint32_t *args, int count)
{
    uint32_t arguments[10] = {object};
    if (count)
        memcpy(arguments + 1, args, (size_t)count * sizeof *args);
    return void_call_guest(MEM32(MEM32(object) + 4 * slot), count + 1, arguments, 1);
}

#define CALL(object, slot, ...) method(object, slot, (uint32_t[]){__VA_ARGS__}, \
    sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t create_device(void)
{
    uint32_t parameters[14] = {scene_size, scene_size, 22, 1, 0, 0, 1, 0, 1};
    const void_shim *create = void_shim_find("d3d9.dll", "Direct3DCreate9", 0);
    if (!create)
        return 0;
    uint32_t adapter = void_call_guest(void_thunk(create->fn, strdup(create->name)), 1,
                                       (uint32_t[]){32}, 1);
    uint32_t storage = void_galloc(sizeof parameters + 4);
    memcpy(GPTR(storage), parameters, sizeof parameters);
    uint32_t result = storage + sizeof parameters;
    if (!adapter || CALL(adapter, 16, 0, 1, 0, 0x20, storage, result))
        return 0;
    return MEM32(result);
}

static uint32_t create_texture(uint32_t device)
{
    static const uint8_t bc1[] = {0x00, 0xf8, 0xe0, 0x07, 0x50, 0x50, 0x50, 0x50};
    uint32_t result = void_galloc(12), locked = result + 4;
    if (CALL(device, device_create_texture, 4, 4, 1, 0, 0x31545844, 1, result, 0))
        return 0;
    uint32_t texture = MEM32(result);
    if (!texture || CALL(texture, texture_lock, 0, locked, 0, 0) || MEM32(locked) != sizeof bc1)
        return 0;
    memcpy(GPTR(MEM32(locked + 4)), bc1, sizeof bc1);
    if (CALL(texture, texture_unlock, 0))
        return 0;
    return texture;
}

static uint32_t create_vertices(uint32_t device)
{
    static const float vertices[][6] = {
        {16, 16, 0, 1, 0, 0}, {48, 16, 0, 1, 1, 0},
        {16, 48, 0, 1, 0, 1}, {48, 48, 0, 1, 1, 1},
    };
    uint32_t result = void_galloc(8), locked = result + 4;
    if (CALL(device, device_create_vertex_buffer, sizeof vertices, 0, vertex_format, 1,
             result, 0))
        return 0;
    uint32_t buffer = MEM32(result);
    if (!buffer || CALL(buffer, buffer_lock, 0, 0, locked, 0))
        return 0;
    memcpy(GPTR(MEM32(locked)), vertices, sizeof vertices);
    return method(buffer, buffer_unlock, NULL, 0) ? 0 : buffer;
}

static int draw_quad(uint32_t device, uint32_t texture, uint32_t buffer)
{
    return !CALL(device, device_set_render_state, 22, 1) &&
           !CALL(device, device_set_texture, 0, texture) &&
           !CALL(device, device_set_sampler_state, 0, 5, 1) &&
           !CALL(device, device_set_sampler_state, 0, 6, 1) &&
           !CALL(device, device_set_fvf, vertex_format) &&
           !CALL(device, device_set_stream, 0, buffer, 0, 6 * sizeof(float)) &&
           !CALL(device, device_clear, 0, 0, 1, 0xff204080, 0, 0) &&
           !method(device, device_begin_scene, NULL, 0) &&
           !CALL(device, device_draw_primitive, 5, 0, 2) &&
           !method(device, device_end_scene, NULL, 0);
}

static int verify_frame(uint32_t *checksum)
{
    static const uint32_t coordinates[GLES_SAMPLE_COUNT][2] = {{8, 8}, {24, 32}, {40, 32}};
    uint8_t samples[GLES_SAMPLE_COUNT][4];
    for (unsigned index = 0; index < GLES_SAMPLE_COUNT; ++index) {
        uint32_t x = coordinates[index][0], y = coordinates[index][1];
        uint32_t rect[] = {x, y, x + 1, y + 1};
        float rgba[4];
        if (!s2r_read_rgba(g_d3d_device->backbuffer, rect, rgba) || glGetError() != GL_NO_ERROR)
            return 0;
        for (unsigned channel = 0; channel < 4; ++channel)
            samples[index][channel] = (uint8_t)(rgba[channel] * 255.0f + 0.5f);
        void_log("pixel %u,%u = %u,%u,%u,%u", x, y, samples[index][0],
                 samples[index][1], samples[index][2], samples[index][3]);
    }
    return switch_gles_check_pixels(samples, checksum);
}

static int fail(const char *stage)
{
    char line[128];
    snprintf(line, sizeof line, "SIMS2_SWITCH_GLES_FAIL %s", stage);
    switch_gles_report(line);
    return 1;
}

int main(void)
{
    switch_gles_report("SIMS2_SWITCH_GLES_BEGIN");
    setenv("S2_RENDER_THREAD", "0", 1);
    uint32_t device = create_device();
    if (!device)
        return fail("CreateDevice");
    uint32_t texture = create_texture(device);
    if (!texture)
        return fail("BC1_texture");
    uint32_t buffer = create_vertices(device);
    if (!buffer)
        return fail("vertex_buffer");
    if (!draw_quad(device, texture, buffer))
        return fail("draw_quad");
    if (CALL(device, device_present, 0, 0, 0, 0) || !s2r_renderer_has_presented())
        return fail("Present");
    uint32_t checksum;
    if (!verify_frame(&checksum))
        return fail("pixels");
    char line[80];
    snprintf(line, sizeof line, "SIMS2_SWITCH_GLES_FRAME_OK %08x", (unsigned)checksum);
    switch_gles_report(line);
    return 0;
}
