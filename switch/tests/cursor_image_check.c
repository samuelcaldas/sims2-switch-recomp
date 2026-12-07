/* Host check for cursor_image: Windows .cur and .ani decoding to RGBA frames. The inputs are tiny byte arrays
 * built here; no game file is read. */
#include <stdlib.h>
#include <string.h>

#include "check_support.h"
#include "cursor_image.h"

#define BUFFER_BYTES 8192

struct builder {
    uint8_t bytes[BUFFER_BYTES];
    size_t used;
};

static void put8(struct builder *builder, uint8_t value) { builder->bytes[builder->used++] = value; }
static void put16(struct builder *builder, uint16_t value) { put8(builder, value & 0xFF); put8(builder, value >> 8); }
static void put32(struct builder *builder, uint32_t value) { put16(builder, value & 0xFFFF); put16(builder, value >> 16); }

/* One-entry .cur: header, directory entry, BITMAPINFOHEADER (height doubled), palette, XOR rows, AND rows. Rows are
 * bottom-up and padded to 4 bytes, as in the format. xor_rows and and_rows are given bottom-up, already padded. */
static void build_cur(struct builder *builder, uint32_t width, uint32_t height, uint16_t bits, int hot_x, int hot_y,
                      const uint8_t *palette, uint32_t palette_entries, const uint8_t *xor_rows, size_t xor_size,
                      const uint8_t *and_rows, size_t and_size)
{
    uint32_t image_size = 40 + palette_entries * 4 + (uint32_t)xor_size + (uint32_t)and_size;
    builder->used = 0;
    put16(builder, 0); put16(builder, 2); put16(builder, 1);
    put8(builder, (uint8_t)width); put8(builder, (uint8_t)height); put8(builder, 0); put8(builder, 0);
    put16(builder, (uint16_t)hot_x); put16(builder, (uint16_t)hot_y);
    put32(builder, image_size); put32(builder, 22);
    put32(builder, 40); put32(builder, width); put32(builder, height * 2); put16(builder, 1); put16(builder, bits);
    put32(builder, 0); put32(builder, (uint32_t)(xor_size + and_size)); put32(builder, 0); put32(builder, 0);
    put32(builder, palette_entries); put32(builder, 0);
    for (uint32_t index = 0; index < palette_entries * 4; ++index)
        put8(builder, palette[index]);
    for (size_t index = 0; index < xor_size; ++index) put8(builder, xor_rows[index]);
    for (size_t index = 0; index < and_size; ++index) put8(builder, and_rows[index]);
}

static const uint8_t black_white[8] = {0, 0, 0, 0, 255, 255, 255, 0}; /* BGRA: index 0 black, 1 white */

static void rgba_at(const struct cursor_frame *frame, uint32_t x, uint32_t y, uint8_t out[4])
{
    memcpy(out, frame->rgba + ((size_t)y * frame->width + x) * 4, 4);
}

#define CHECK_PIXEL(frame, x, y, red, green, blue, alpha) \
    do { uint8_t px[4]; rgba_at((frame), (x), (y), px); \
         CHECK_EQ(px[0], (red)); CHECK_EQ(px[1], (green)); CHECK_EQ(px[2], (blue)); CHECK_EQ(px[3], (alpha)); } while (0)

/* A 2x2 monochrome cursor. Bottom-up rows: the file lists row 1 first, then row 0. Row bytes are padded to 4. */
static void monochrome_pixels_follow_the_and_xor_table(void)
{
    struct builder cursor;
    struct cursor_image image;
    /* image row 0: pixel0 (AND0,XOR0) black, pixel1 (AND0,XOR1) white; row 1: pixel0 (AND1,XOR0) transparent,
     * pixel1 (AND1,XOR1) invert. Bits are MSB first. */
    const uint8_t xor_rows[8] = {0x40, 0, 0, 0,   /* file row 0 = image row 1: 01 -> pixel1 XOR 1 */
                                 0x40, 0, 0, 0};  /* image row 0: 01 */
    const uint8_t and_rows[8] = {0xC0, 0, 0, 0,   /* image row 1: 11 */
                                 0x00, 0, 0, 0};  /* image row 0: 00 */
    build_cur(&cursor, 2, 2, 1, 1, 0, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_OK);
    CHECK_EQ(image.frame_count, 1);
    CHECK_EQ(image.frames[0].width, 2);
    CHECK_EQ(image.frames[0].height, 2);
    CHECK_EQ(image.frames[0].hotspot_x, 1);
    CHECK_EQ(image.frames[0].hotspot_y, 0);
    CHECK_PIXEL(&image.frames[0], 0, 0, 0, 0, 0, 255);
    CHECK_PIXEL(&image.frames[0], 1, 0, 255, 255, 255, 255);
    CHECK_PIXEL(&image.frames[0], 0, 1, 0, 0, 0, 255);   /* transparent pixel beside the invert pixel: outline */
    CHECK_PIXEL(&image.frames[0], 1, 1, 255, 255, 255, 255); /* invert pixel: white */
    cursor_image_release(&image);
}

static void a_transparent_pixel_far_from_invert_pixels_stays_transparent(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t and_rows[12] = {0xE0, 0, 0, 0, 0xE0, 0, 0, 0, 0xE0, 0, 0, 0}; /* 3x3, every pixel transparent */
    build_cur(&cursor, 3, 3, 1, 0, 0, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_OK);
    CHECK_PIXEL(&image.frames[0], 1, 1, 0, 0, 0, 0);
    cursor_image_release(&image);
}

static void eight_bit_cursors_use_the_palette_and_the_and_mask_for_transparency(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t palette[8] = {10, 20, 30, 0, 40, 50, 60, 0}; /* BGRA: index0 = RGB(30,20,10), index1 = RGB(60,50,40) */
    const uint8_t xor_rows[8] = {1, 0, 0, 0,   /* file row 0 = image row 1: pixel0 index1, pixel1 index0 */
                                 0, 1, 0, 0};  /* image row 0: pixel0 index0, pixel1 index1 */
    const uint8_t and_rows[8] = {0x40, 0, 0, 0,   /* image row 1: pixel1 transparent */
                                 0x00, 0, 0, 0};
    build_cur(&cursor, 2, 2, 8, 0, 0, palette, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_OK);
    CHECK_PIXEL(&image.frames[0], 0, 0, 30, 20, 10, 255);
    CHECK_PIXEL(&image.frames[0], 1, 0, 60, 50, 40, 255);
    CHECK_PIXEL(&image.frames[0], 0, 1, 60, 50, 40, 255);
    CHECK_PIXEL(&image.frames[0], 1, 1, 0, 0, 0, 0);
    cursor_image_release(&image);
}

static void thirty_two_bit_cursors_keep_their_alpha(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[8] = {1, 2, 3, 128,  4, 5, 6, 255}; /* file row 0 = image row 0 for a 2x1 cursor */
    const uint8_t and_rows[4] = {0, 0, 0, 0};
    build_cur(&cursor, 2, 1, 32, 0, 0, NULL, 0, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_OK);
    CHECK_PIXEL(&image.frames[0], 0, 0, 3, 2, 1, 128);
    CHECK_PIXEL(&image.frames[0], 1, 0, 6, 5, 4, 255);
    cursor_image_release(&image);
}

static void damaged_files_are_refused_without_a_crash(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[8] = {0};
    const uint8_t and_rows[8] = {0};
    build_cur(&cursor, 2, 2, 1, 0, 0, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(NULL, 10, &image), CURSOR_IMAGE_BAD_HEADER);
    CHECK_EQ(cursor_image_decode(cursor.bytes, 0, &image), CURSOR_IMAGE_BAD_HEADER);
    CHECK_EQ(cursor_image_decode(cursor.bytes, 5, &image), CURSOR_IMAGE_TRUNCATED);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used - 1, &image), CURSOR_IMAGE_TRUNCATED);
    cursor.bytes[2] = 3; /* neither an icon nor a cursor */
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_BAD_HEADER);
    cursor.bytes[2] = 2;
    cursor.bytes[4] = 0; /* zero entries */
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_NO_FRAMES);
    cursor.bytes[4] = 1;
    cursor.bytes[22 + 14] = 7; /* bits per pixel the decoder does not support */
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_UNSUPPORTED);
}

/* The game's movein.cur is an icon file (type 1) with a .cur name; Windows loads it as a cursor. Its entry has no
 * hotspot (the fields are planes and bit count, 0 there), so the hotspot is the top-left corner. */
static void an_icon_file_named_cur_loads_with_the_hotspot_at_the_corner(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[8] = {0};
    const uint8_t and_rows[8] = {0};
    build_cur(&cursor, 2, 2, 1, 1, 1, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    cursor.bytes[2] = 1;
    cursor.bytes[10] = 1; cursor.bytes[12] = 1; /* planes and bits as many icon files carry them */
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_OK);
    CHECK_EQ(image.frames[0].hotspot_x, 0);
    CHECK_EQ(image.frames[0].hotspot_y, 0);
    cursor_image_release(&image);
}

static void a_hotspot_outside_the_image_is_refused(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[8] = {0};
    const uint8_t and_rows[8] = {0};
    build_cur(&cursor, 2, 2, 1, 5, 0, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_BAD_HEADER);
}

static void an_oversized_image_is_refused(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[4] = {0};
    const uint8_t and_rows[4] = {0};
    build_cur(&cursor, 2, 2, 1, 0, 0, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    cursor.bytes[22 + 4] = 0xFF; cursor.bytes[22 + 5] = 0xFF; /* width 65535 in the info header */
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_TOO_LARGE);
}

/* An .ani with two frames shown for 6 and 12 jiffies, sequence 0,1. */
static void build_ani(struct builder *ani, const struct builder *first, const struct builder *second, int with_rate)
{
    uint32_t frames_size = 4 + 8 + (uint32_t)first->used + 8 + (uint32_t)second->used;
    uint32_t total;
    ani->used = 0;
    put32(ani, 0x46464952); put32(ani, 0); put32(ani, 0x4E4F4341); /* RIFF size ACON */
    put32(ani, 0x68696E61); put32(ani, 36);                         /* anih */
    put32(ani, 36); put32(ani, 2); put32(ani, 2); put32(ani, 0); put32(ani, 0); put32(ani, 0); put32(ani, 0);
    put32(ani, 6); put32(ani, 1);
    if (with_rate) {
        put32(ani, 0x65746172); put32(ani, 8); put32(ani, 6); put32(ani, 12); /* rate */
    }
    put32(ani, 0x5453494C); put32(ani, frames_size); put32(ani, 0x6D617266);  /* LIST fram */
    put32(ani, 0x6E6F6369); put32(ani, (uint32_t)first->used);
    for (size_t index = 0; index < first->used; ++index) put8(ani, first->bytes[index]);
    put32(ani, 0x6E6F6369); put32(ani, (uint32_t)second->used);
    for (size_t index = 0; index < second->used; ++index) put8(ani, second->bytes[index]);
    total = (uint32_t)ani->used - 8;
    ani->bytes[4] = total & 0xFF; ani->bytes[5] = (total >> 8) & 0xFF;
}

static void animated_cursors_decode_every_frame_and_follow_their_timing(void)
{
    struct builder first, second, ani;
    struct cursor_image image;
    const uint8_t xor_a[8] = {0}; const uint8_t and_a[8] = {0};
    const uint8_t xor_b[8] = {0x40, 0, 0, 0, 0x40, 0, 0, 0}; const uint8_t and_b[8] = {0};
    build_cur(&first, 2, 2, 1, 0, 0, black_white, 2, xor_a, sizeof xor_a, and_a, sizeof and_a);
    build_cur(&second, 2, 2, 1, 0, 0, black_white, 2, xor_b, sizeof xor_b, and_b, sizeof and_b);
    build_ani(&ani, &first, &second, 1);
    CHECK_EQ(cursor_image_decode(ani.bytes, ani.used, &image), CURSOR_IMAGE_OK);
    CHECK_EQ(image.frame_count, 2);
    CHECK_EQ(image.step_count, 2);
    CHECK_EQ(cursor_image_frame_at(&image, 0), 0);
    CHECK_EQ(cursor_image_frame_at(&image, 99), 0);   /* 6 jiffies = 100 ms */
    CHECK_EQ(cursor_image_frame_at(&image, 100), 1);
    CHECK_EQ(cursor_image_frame_at(&image, 299), 1);  /* 12 jiffies = 200 ms */
    CHECK_EQ(cursor_image_frame_at(&image, 300), 0);  /* loops */
    CHECK_PIXEL(&image.frames[1], 1, 0, 255, 255, 255, 255);
    cursor_image_release(&image);
}

static void an_ani_without_a_rate_chunk_uses_the_default_rate(void)
{
    struct builder first, second, ani;
    struct cursor_image image;
    const uint8_t xor_a[8] = {0}; const uint8_t and_a[8] = {0};
    build_cur(&first, 2, 2, 1, 0, 0, black_white, 2, xor_a, sizeof xor_a, and_a, sizeof and_a);
    build_cur(&second, 2, 2, 1, 0, 0, black_white, 2, xor_a, sizeof xor_a, and_a, sizeof and_a);
    build_ani(&ani, &first, &second, 0);
    CHECK_EQ(cursor_image_decode(ani.bytes, ani.used, &image), CURSOR_IMAGE_OK);
    CHECK_EQ(cursor_image_frame_at(&image, 99), 0);   /* default rate 6 jiffies = 100 ms */
    CHECK_EQ(cursor_image_frame_at(&image, 100), 1);
    cursor_image_release(&image);
}

static void a_still_cursor_always_shows_its_one_frame(void)
{
    struct builder cursor;
    struct cursor_image image;
    const uint8_t xor_rows[8] = {0};
    const uint8_t and_rows[8] = {0};
    build_cur(&cursor, 2, 2, 1, 0, 0, black_white, 2, xor_rows, sizeof xor_rows, and_rows, sizeof and_rows);
    CHECK_EQ(cursor_image_decode(cursor.bytes, cursor.used, &image), CURSOR_IMAGE_OK);
    CHECK_EQ(cursor_image_frame_at(&image, 0), 0);
    CHECK_EQ(cursor_image_frame_at(&image, 123456789), 0);
    cursor_image_release(&image);
    CHECK_EQ(cursor_image_frame_at(&image, 5), 0); /* a released image answers 0, never crashes */
}

int main(void)
{
    monochrome_pixels_follow_the_and_xor_table();
    a_transparent_pixel_far_from_invert_pixels_stays_transparent();
    eight_bit_cursors_use_the_palette_and_the_and_mask_for_transparency();
    thirty_two_bit_cursors_keep_their_alpha();
    damaged_files_are_refused_without_a_crash();
    an_icon_file_named_cur_loads_with_the_hotspot_at_the_corner();
    a_hotspot_outside_the_image_is_refused();
    an_oversized_image_is_refused();
    animated_cursors_decode_every_frame_and_follow_their_timing();
    an_ani_without_a_rate_chunk_uses_the_default_rate();
    a_still_cursor_always_shows_its_one_frame();
    return check_finish("cursor_image");
}
