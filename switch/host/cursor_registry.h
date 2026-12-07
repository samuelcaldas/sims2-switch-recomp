/* cursor_registry: the cursors the game loaded (LoadCursorFromFileA), which one is current (SetCursor), the
 * Win32 ShowCursor counter, and the picture the overlay should draw now.
 *
 * Purpose: the host user32 stubs hand the game opaque handles; this keeps what is behind them so the renderer
 * can draw the game's own cursor. Pure: no locking (the caller serialises), no clock (callers pass now_ms).
 * Rules: handles are nonzero; a slot is reused only after cursor_registry_remove and then gets a different
 * handle (the generation sits above the slot index), so a stale handle never reaches a new cursor. The registry
 * owns an added image; a refused add leaves the image with the caller. The ShowCursor counter starts at 0
 * (visible) as on Windows with a mouse; the overlay is wanted only when the counter is >= 0 and the current
 * handle is a cursor this registry holds (an OS cursor handle the game got from LoadCursorA shows nothing).
 * serial: changes whenever the picture changes (another cursor, another animation frame, or the same handle
 * reloaded); equal serials mean the pixels are identical, so the renderer uploads only on a change. An
 * animation restarts from its first step when it is selected with SetCursor.
 */
#ifndef SWITCH_HOST_CURSOR_REGISTRY_H
#define SWITCH_HOST_CURSOR_REGISTRY_H

#include <stdint.h>

#include "cursor_image.h"

#define CURSOR_REGISTRY_CAPACITY 192u
#define CURSOR_REGISTRY_PIXEL_BYTES (CURSOR_IMAGE_MAX_SIDE * CURSOR_IMAGE_MAX_SIDE * 4u)

struct cursor_slot {
    struct cursor_image image;
    uint32_t handle;
    uint32_t generation;
};

struct cursor_registry {
    struct cursor_slot slots[CURSOR_REGISTRY_CAPACITY];
    uint32_t current;
    uint64_t current_since_ms;
    int32_t show_counter;
    uint32_t selections; /* bumped by every SetCursor, part of the serial */
};

struct cursor_overlay {
    uint32_t width, height;
    int32_t hotspot_x, hotspot_y;
    uint64_t serial;
};

void cursor_registry_init(struct cursor_registry *registry);

/* Takes the image (on success *image is emptied) and returns its handle; 0 when full or the image is empty. */
uint32_t cursor_registry_add(struct cursor_registry *registry, struct cursor_image *image);

/* Frees the cursor; 0 when the handle is not held. Removing the current cursor clears the current handle. */
int cursor_registry_remove(struct cursor_registry *registry, uint32_t handle);

int cursor_registry_knows(const struct cursor_registry *registry, uint32_t handle);

/* SetCursor: returns the previous current handle (0 at first). The handle may be one the registry never held. */
uint32_t cursor_registry_set_current(struct cursor_registry *registry, uint32_t handle, uint64_t now_ms);
uint32_t cursor_registry_current(const struct cursor_registry *registry);

/* ShowCursor(show != 0 increments, else decrements); returns the new counter. */
int32_t cursor_registry_show(struct cursor_registry *registry, int show);

/* 1 when the ShowCursor counter is >= 0 (the cursor is shown as far as the game is concerned). */
int cursor_registry_visible(const struct cursor_registry *registry);

/* 1 and fills *out and rgba (CURSOR_REGISTRY_PIXEL_BYTES is always enough) when a cursor should be drawn. */
int cursor_registry_overlay(const struct cursor_registry *registry, uint64_t now_ms, struct cursor_overlay *out,
                            uint8_t *rgba);

void cursor_registry_release_all(struct cursor_registry *registry);

#endif
