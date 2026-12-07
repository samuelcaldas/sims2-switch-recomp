/* cursor_image: see cursor_image.h. */
#include "cursor_image.h"

#include <stdlib.h>
#include <string.h>

#define JIFFIES_PER_SECOND 60u
#define DEFAULT_JIFFIES 6u
#define CUR_HEADER_BYTES 6u
#define CUR_ENTRY_BYTES 16u
#define INFO_HEADER_BYTES 40u
#define MAX_PALETTE 256u

struct view {
    const uint8_t *bytes;
    size_t size;
};

static uint32_t read16(const uint8_t *at) { return (uint32_t)at[0] | (uint32_t)at[1] << 8; }
static uint32_t read32(const uint8_t *at) { return read16(at) | read16(at + 2) << 16; }

static size_t row_bytes(uint32_t width, uint32_t bits) { return (((size_t)width * bits + 31u) / 32u) * 4u; }

struct dib {
    uint32_t width, height, bits;
    const uint8_t *palette;
    uint32_t palette_entries;
    const uint8_t *xor_rows;
    const uint8_t *and_rows;
};

static int pixel_bit(const uint8_t *rows, size_t stride, uint32_t x, uint32_t y_from_bottom)
{
    return (rows[stride * y_from_bottom + x / 8u] >> (7u - x % 8u)) & 1;
}

static void set_pixel(uint8_t *out, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha)
{
    out[0] = red; out[1] = green; out[2] = blue; out[3] = alpha;
}

static void palette_color(const struct dib *dib, uint32_t index, uint8_t *rgb)
{
    const uint8_t *entry = dib->palette + (size_t)(index < dib->palette_entries ? index : 0) * 4u;
    rgb[0] = entry[2]; rgb[1] = entry[1]; rgb[2] = entry[0];
}

/* Monochrome: AND/XOR table; returns 1 for an "invert" pixel. */
static int mono_pixel(const struct dib *dib, uint32_t x, uint32_t y, uint8_t *out)
{
    uint32_t row = dib->height - 1u - y;
    int and_bit = pixel_bit(dib->and_rows, row_bytes(dib->width, 1), x, row);
    int xor_bit = pixel_bit(dib->xor_rows, row_bytes(dib->width, 1), x, row);
    uint8_t rgb[3];
    palette_color(dib, (uint32_t)xor_bit, rgb);
    int lit = rgb[0] || rgb[1] || rgb[2];
    if (and_bit && !lit)
        set_pixel(out, 0, 0, 0, 0);
    else if (and_bit)
        set_pixel(out, 255, 255, 255, 255);
    else
        set_pixel(out, rgb[0], rgb[1], rgb[2], 255);
    return and_bit && lit;
}

static void indexed_pixel(const struct dib *dib, uint32_t x, uint32_t y, uint8_t *out)
{
    uint32_t row = dib->height - 1u - y;
    int transparent = pixel_bit(dib->and_rows, row_bytes(dib->width, 1), x, row);
    uint8_t rgb[3];
    palette_color(dib, dib->xor_rows[row_bytes(dib->width, 8) * row + x], rgb);
    if (transparent)
        set_pixel(out, 0, 0, 0, 0);
    else
        set_pixel(out, rgb[0], rgb[1], rgb[2], 255);
}

static int has_alpha(const struct dib *dib)
{
    for (uint32_t index = 0; index < dib->width * dib->height; ++index) {
        uint32_t row = index / dib->width, x = index % dib->width;
        if (dib->xor_rows[row_bytes(dib->width, 32) * row + x * 4u + 3u])
            return 1;
    }
    return 0;
}

static void true_color_pixel(const struct dib *dib, uint32_t x, uint32_t y, int alpha_given, uint8_t *out)
{
    uint32_t row = dib->height - 1u - y;
    const uint8_t *pixel = dib->xor_rows + row_bytes(dib->width, 32) * row + x * 4u;
    int transparent = !alpha_given && pixel_bit(dib->and_rows, row_bytes(dib->width, 1), x, row);
    if (transparent)
        set_pixel(out, 0, 0, 0, 0);
    else
        set_pixel(out, pixel[2], pixel[1], pixel[0], alpha_given ? pixel[3] : 255);
}

/* Transparent pixels touching an invert pixel become black so the white shape keeps an outline. */
static void outline_inverts(uint8_t *rgba, const uint8_t *invert, uint32_t width, uint32_t height)
{
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint8_t *pixel = rgba + ((size_t)y * width + x) * 4u;
            int near_invert = (x > 0 && invert[y * width + x - 1]) || (x + 1 < width && invert[y * width + x + 1]) ||
                              (y > 0 && invert[(y - 1) * width + x]) || (y + 1 < height && invert[(y + 1) * width + x]);
            if (pixel[3] == 0 && near_invert)
                set_pixel(pixel, 0, 0, 0, 255);
        }
    }
}

static enum cursor_image_status paint_mono(const struct dib *dib, uint8_t *rgba)
{
    uint8_t *invert = calloc((size_t)dib->width * dib->height, 1);
    if (!invert)
        return CURSOR_IMAGE_OUT_OF_MEMORY;
    for (uint32_t y = 0; y < dib->height; ++y)
        for (uint32_t x = 0; x < dib->width; ++x)
            invert[y * dib->width + x] = (uint8_t)mono_pixel(dib, x, y, rgba + ((size_t)y * dib->width + x) * 4u);
    outline_inverts(rgba, invert, dib->width, dib->height);
    free(invert);
    return CURSOR_IMAGE_OK;
}

static enum cursor_image_status paint(const struct dib *dib, uint8_t *rgba)
{
    int alpha_given = dib->bits == 32 && has_alpha(dib);
    if (dib->bits == 1)
        return paint_mono(dib, rgba);
    for (uint32_t y = 0; y < dib->height; ++y) {
        for (uint32_t x = 0; x < dib->width; ++x) {
            uint8_t *out = rgba + ((size_t)y * dib->width + x) * 4u;
            if (dib->bits == 8)
                indexed_pixel(dib, x, y, out);
            else
                true_color_pixel(dib, x, y, alpha_given, out);
        }
    }
    return CURSOR_IMAGE_OK;
}

static enum cursor_image_status read_info(const struct view *image, struct dib *dib)
{
    const uint8_t *info = image->bytes;
    uint32_t compression = 0, used = 0, palette_entries = 0;
    if (image->size < INFO_HEADER_BYTES)
        return CURSOR_IMAGE_TRUNCATED;
    dib->width = read32(info + 4);
    dib->height = read32(info + 8) / 2u;
    dib->bits = read16(info + 14);
    compression = read32(info + 16);
    used = read32(info + 32);
    if (dib->width > CURSOR_IMAGE_MAX_SIDE || dib->height > CURSOR_IMAGE_MAX_SIDE)
        return CURSOR_IMAGE_TOO_LARGE;
    if (read32(info) != INFO_HEADER_BYTES || !dib->width || !dib->height)
        return CURSOR_IMAGE_BAD_HEADER;
    if (compression != 0 || (dib->bits != 1 && dib->bits != 8 && dib->bits != 32))
        return CURSOR_IMAGE_UNSUPPORTED;
    if (dib->bits <= 8)
        palette_entries = used ? used : 1u << dib->bits;
    if (palette_entries > MAX_PALETTE)
        return CURSOR_IMAGE_BAD_HEADER;
    dib->palette = info + INFO_HEADER_BYTES;
    dib->palette_entries = palette_entries;
    return CURSOR_IMAGE_OK;
}

static enum cursor_image_status locate_rows(const struct view *image, struct dib *dib)
{
    size_t palette_end = INFO_HEADER_BYTES + (size_t)dib->palette_entries * 4u;
    size_t xor_size = row_bytes(dib->width, dib->bits) * dib->height;
    size_t and_size = row_bytes(dib->width, 1) * dib->height;
    if (image->size < palette_end || image->size - palette_end < xor_size ||
        image->size - palette_end - xor_size < and_size)
        return CURSOR_IMAGE_TRUNCATED;
    dib->xor_rows = image->bytes + palette_end;
    dib->and_rows = dib->xor_rows + xor_size;
    return CURSOR_IMAGE_OK;
}

static enum cursor_image_status check_hotspot(const struct dib *dib, uint32_t hot_x, uint32_t hot_y)
{
    return hot_x < dib->width && hot_y < dib->height ? CURSOR_IMAGE_OK : CURSOR_IMAGE_BAD_HEADER;
}

static enum cursor_image_status fill_frame(const struct view *image, uint32_t hot_x, uint32_t hot_y,
                                           struct cursor_frame *frame)
{
    struct dib dib = {0};
    enum cursor_image_status status = read_info(image, &dib);
    if (status == CURSOR_IMAGE_OK)
        status = check_hotspot(&dib, hot_x, hot_y);
    if (status == CURSOR_IMAGE_OK)
        status = locate_rows(image, &dib);
    if (status != CURSOR_IMAGE_OK)
        return status;
    frame->rgba = calloc((size_t)dib.width * dib.height, 4);
    if (!frame->rgba)
        return CURSOR_IMAGE_OUT_OF_MEMORY;
    frame->width = dib.width;
    frame->height = dib.height;
    frame->hotspot_x = (int32_t)hot_x;
    frame->hotspot_y = (int32_t)hot_y;
    status = paint(&dib, frame->rgba);
    if (status != CURSOR_IMAGE_OK) {
        free(frame->rgba);
        frame->rgba = NULL;
    }
    return status;
}

/* One .cur: directory header, then the first entry's image. */
static enum cursor_image_status decode_cur(const struct view *file, struct cursor_frame *frame)
{
    const uint8_t *entry = file->bytes + CUR_HEADER_BYTES;
    struct view image;
    uint32_t length, offset, kind;
    if (file->size < CUR_HEADER_BYTES + CUR_ENTRY_BYTES)
        return CURSOR_IMAGE_TRUNCATED;
    kind = read16(file->bytes + 2);
    if (read16(file->bytes) != 0 || (kind != 1 && kind != 2))
        return CURSOR_IMAGE_BAD_HEADER;
    if (read16(file->bytes + 4) == 0)
        return CURSOR_IMAGE_NO_FRAMES;
    length = read32(entry + 8);
    offset = read32(entry + 12);
    if (offset > file->size || length > file->size - offset)
        return CURSOR_IMAGE_TRUNCATED;
    image.bytes = file->bytes + offset;
    image.size = length;
    /* an icon file (type 1) has planes and bit count where a cursor has its hotspot: Windows loads it with the
     * hotspot at the corner (the game ships movein.cur like that) */
    return fill_frame(&image, kind == 2 ? read16(entry + 4) : 0, kind == 2 ? read16(entry + 6) : 0, frame);
}

static enum cursor_image_status decode_single(const struct view *file, struct cursor_image *out)
{
    enum cursor_image_status status;
    out->frames = calloc(1, sizeof *out->frames);
    if (!out->frames)
        return CURSOR_IMAGE_OUT_OF_MEMORY;
    status = decode_cur(file, &out->frames[0]);
    if (status == CURSOR_IMAGE_OK)
        out->frame_count = 1;
    return status;
}

/* ---- animated cursors (RIFF ACON) ---- */

#define TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)
#define RIFF_HEADER_BYTES 12u
#define ANIH_BYTES 36u

struct ani_parts {
    struct view rates, sequence, frames;
    uint32_t step_count, display_rate;
    int have_header;
};

static int ani_chunk(const struct view *file, size_t at, uint32_t *id, struct view *data, size_t *next)
{
    uint32_t length;
    if (file->size < at || file->size - at < 8u)
        return 0;
    *id = read32(file->bytes + at);
    length = read32(file->bytes + at + 4);
    if (length > file->size - at - 8u)
        return 0;
    data->bytes = file->bytes + at + 8u;
    data->size = length;
    *next = at + 8u + length + (length & 1u);
    return 1;
}

static void note_chunk(uint32_t id, const struct view *data, struct ani_parts *parts)
{
    if (id == TAG('a', 'n', 'i', 'h') && data->size >= ANIH_BYTES) {
        parts->step_count = read32(data->bytes + 12);
        parts->display_rate = read32(data->bytes + 28);
        parts->have_header = 1;
    } else if (id == TAG('r', 'a', 't', 'e')) {
        parts->rates = *data;
    } else if (id == TAG('s', 'e', 'q', ' ')) {
        parts->sequence = *data;
    } else if (id == TAG('L', 'I', 'S', 'T') && data->size >= 4u && read32(data->bytes) == TAG('f', 'r', 'a', 'm')) {
        parts->frames.bytes = data->bytes + 4;
        parts->frames.size = data->size - 4u;
    }
}

static int scan_ani(const struct view *file, struct ani_parts *parts)
{
    size_t at = RIFF_HEADER_BYTES, next = 0;
    uint32_t id;
    struct view data;
    while (ani_chunk(file, at, &id, &data, &next)) {
        note_chunk(id, &data, parts);
        at = next;
    }
    return parts->have_header && parts->frames.bytes != NULL;
}

static enum cursor_image_status decode_ani_frames(const struct view *list, struct cursor_image *out)
{
    size_t at = 0, next = 0;
    uint32_t id;
    struct view data;
    out->frames = calloc(CURSOR_IMAGE_MAX_FRAMES, sizeof *out->frames);
    if (!out->frames)
        return CURSOR_IMAGE_OUT_OF_MEMORY;
    while (out->frame_count < CURSOR_IMAGE_MAX_FRAMES && ani_chunk(list, at, &id, &data, &next)) {
        at = next;
        if (id != TAG('i', 'c', 'o', 'n'))
            continue;
        enum cursor_image_status status = decode_cur(&data, &out->frames[out->frame_count]);
        if (status != CURSOR_IMAGE_OK)
            return status;
        ++out->frame_count;
    }
    return out->frame_count ? CURSOR_IMAGE_OK : CURSOR_IMAGE_NO_FRAMES;
}

static uint32_t jiffies_of(const struct ani_parts *parts, uint32_t step)
{
    uint32_t value = parts->display_rate ? parts->display_rate : DEFAULT_JIFFIES;
    if ((size_t)step * 4u + 4u <= parts->rates.size)
        value = read32(parts->rates.bytes + (size_t)step * 4u);
    return value ? value : 1u;
}

static uint32_t frame_of(const struct ani_parts *parts, uint32_t step, uint32_t frame_count)
{
    uint32_t frame = step;
    if ((size_t)step * 4u + 4u <= parts->sequence.size)
        frame = read32(parts->sequence.bytes + (size_t)step * 4u);
    return frame % frame_count;
}

static enum cursor_image_status build_steps(const struct ani_parts *parts, struct cursor_image *out)
{
    uint32_t count = parts->step_count ? parts->step_count : out->frame_count;
    if (count > CURSOR_IMAGE_MAX_STEPS)
        count = CURSOR_IMAGE_MAX_STEPS;
    out->steps = calloc(count, sizeof *out->steps);
    if (!out->steps)
        return CURSOR_IMAGE_OUT_OF_MEMORY;
    for (uint32_t step = 0; step < count; ++step) {
        out->steps[step].frame = frame_of(parts, step, out->frame_count);
        out->steps[step].jiffies = jiffies_of(parts, step);
        out->total_jiffies += out->steps[step].jiffies;
    }
    out->step_count = count;
    return CURSOR_IMAGE_OK;
}

static enum cursor_image_status decode_ani(const struct view *file, struct cursor_image *out)
{
    struct ani_parts parts = {0};
    enum cursor_image_status status;
    if (!scan_ani(file, &parts))
        return CURSOR_IMAGE_BAD_HEADER;
    status = decode_ani_frames(&parts.frames, out);
    return status == CURSOR_IMAGE_OK ? build_steps(&parts, out) : status;
}

enum cursor_image_status cursor_image_decode(const uint8_t *bytes, size_t size, struct cursor_image *out)
{
    struct view file = {bytes, size};
    enum cursor_image_status status;
    if (!out)
        return CURSOR_IMAGE_BAD_HEADER;
    memset(out, 0, sizeof *out);
    if (!bytes || size == 0)
        return CURSOR_IMAGE_BAD_HEADER;
    if (size < CUR_HEADER_BYTES)
        return CURSOR_IMAGE_TRUNCATED;
    if (size >= RIFF_HEADER_BYTES && read32(bytes) == TAG('R', 'I', 'F', 'F') && read32(bytes + 8) == TAG('A', 'C', 'O', 'N'))
        status = decode_ani(&file, out);
    else
        status = decode_single(&file, out);
    if (status != CURSOR_IMAGE_OK)
        cursor_image_release(out);
    return status;
}

void cursor_image_release(struct cursor_image *image)
{
    if (!image)
        return;
    for (uint32_t index = 0; index < image->frame_count; ++index)
        free(image->frames[index].rgba);
    free(image->frames);
    free(image->steps);
    memset(image, 0, sizeof *image);
}

uint32_t cursor_image_frame_at(const struct cursor_image *image, uint64_t elapsed_ms)
{
    uint64_t jiffy;
    if (!image || image->step_count == 0 || image->total_jiffies == 0)
        return 0;
    jiffy = elapsed_ms * JIFFIES_PER_SECOND / 1000u % image->total_jiffies;
    for (uint32_t step = 0; step < image->step_count; ++step) {
        if (jiffy < image->steps[step].jiffies)
            return image->steps[step].frame;
        jiffy -= image->steps[step].jiffies;
    }
    return 0;
}
