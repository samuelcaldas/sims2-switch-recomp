/* cursor_image: Windows .cur and .ani files decoded to RGBA frames.
 *
 * Purpose: the original game loads about 60 cursors with LoadCursorFromFileA from real files (123 .cur and one
 * animated .ani ship with it); the Switch host has to turn those bytes into pictures the renderer can draw.
 * Rules: pure and host-tested, no game file in the tests. Supported: cursors (type 2) and icon files named .cur (type 1, hotspot at the corner, as Windows loads the game's movein.cur) with 1, 8 or 32 bits per
 * pixel and uncompressed (BI_RGB) data, the first directory entry only; animated cursors (RIFF ACON) whose
 * frames are such cursors. Monochrome pixels follow the AND/XOR table: (0,0) black, (0,1) white, (1,0)
 * transparent, (1,1) "invert the screen"; invert pixels are drawn white and the transparent pixels touching one
 * (4-neighbourhood) black, so the shape stays visible without reading the screen (only edit.cur has any). 8-bit
 * pixels use the palette and the AND mask for transparency; 32-bit pixels use their alpha when any pixel has
 * one, otherwise the AND mask. Transparent pixels are RGBA 0,0,0,0. Frame sides are limited to
 * CURSOR_IMAGE_MAX_SIDE, an animation to CURSOR_IMAGE_MAX_FRAMES frames and CURSOR_IMAGE_MAX_STEPS steps.
 * Animation: steps list (frame, jiffies of 1/60 s); a missing 'rate' chunk uses the header rate (6 when 0), a
 * missing 'seq ' chunk shows frame i at step i. A still cursor has no steps and always shows frame 0.
 * Failure: a status other than CURSOR_IMAGE_OK leaves *out empty (nothing to release); the decoder never reads
 * outside the given bytes.
 */
#ifndef SWITCH_HOST_CURSOR_IMAGE_H
#define SWITCH_HOST_CURSOR_IMAGE_H

#include <stddef.h>
#include <stdint.h>

#define CURSOR_IMAGE_MAX_SIDE 128u
#define CURSOR_IMAGE_MAX_FRAMES 64u
#define CURSOR_IMAGE_MAX_STEPS 256u

enum cursor_image_status {
    CURSOR_IMAGE_OK = 0,
    CURSOR_IMAGE_BAD_HEADER,
    CURSOR_IMAGE_TRUNCATED,
    CURSOR_IMAGE_UNSUPPORTED,
    CURSOR_IMAGE_TOO_LARGE,
    CURSOR_IMAGE_NO_FRAMES,
    CURSOR_IMAGE_OUT_OF_MEMORY
};

struct cursor_frame {
    uint32_t width, height;
    int32_t hotspot_x, hotspot_y;
    uint8_t *rgba; /* width * height * 4 bytes, top row first */
};

struct cursor_step {
    uint32_t frame;
    uint32_t jiffies;
};

struct cursor_image {
    struct cursor_frame *frames;
    uint32_t frame_count;
    struct cursor_step *steps;
    uint32_t step_count;
    uint32_t total_jiffies;
};

enum cursor_image_status cursor_image_decode(const uint8_t *bytes, size_t size, struct cursor_image *out);

/* Frees everything and leaves the image empty; safe on an empty image. */
void cursor_image_release(struct cursor_image *image);

/* The frame to show after elapsed_ms of animation (looping); 0 for a still or an empty image. */
uint32_t cursor_image_frame_at(const struct cursor_image *image, uint64_t elapsed_ms);

#endif
