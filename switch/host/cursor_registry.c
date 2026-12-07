/* cursor_registry: see cursor_registry.h. */
#include "cursor_registry.h"

#include <string.h>

#define HANDLE_BASE 0x00080000u

void cursor_registry_init(struct cursor_registry *registry)
{
    memset(registry, 0, sizeof *registry);
}

static struct cursor_slot *slot_of(const struct cursor_registry *registry, uint32_t handle)
{
    uint32_t index;
    if (handle < HANDLE_BASE)
        return NULL;
    index = (handle - HANDLE_BASE) & 0xFFFu;
    if (index >= CURSOR_REGISTRY_CAPACITY)
        return NULL;
    return registry->slots[index].handle == handle ? (struct cursor_slot *)&registry->slots[index] : NULL;
}

static struct cursor_slot *free_slot(struct cursor_registry *registry)
{
    for (uint32_t index = 0; index < CURSOR_REGISTRY_CAPACITY; ++index)
        if (registry->slots[index].handle == 0)
            return &registry->slots[index];
    return NULL;
}

uint32_t cursor_registry_add(struct cursor_registry *registry, struct cursor_image *image)
{
    struct cursor_slot *slot;
    uint32_t index;
    if (!image->frame_count)
        return 0;
    slot = free_slot(registry);
    if (!slot)
        return 0;
    index = (uint32_t)(slot - registry->slots);
    slot->image = *image;
    memset(image, 0, sizeof *image);
    slot->generation = (slot->generation + 1u) & 0xFFFu;
    /* index in the low 12 bits, generation above: a reused slot gets a different handle */
    slot->handle = HANDLE_BASE + index + (slot->generation << 12);
    return slot->handle;
}

int cursor_registry_remove(struct cursor_registry *registry, uint32_t handle)
{
    struct cursor_slot *slot = slot_of(registry, handle);
    if (!slot)
        return 0;
    cursor_image_release(&slot->image);
    slot->handle = 0;
    if (registry->current == handle)
        registry->current = 0;
    return 1;
}

int cursor_registry_knows(const struct cursor_registry *registry, uint32_t handle)
{
    return slot_of(registry, handle) != NULL;
}

uint32_t cursor_registry_set_current(struct cursor_registry *registry, uint32_t handle, uint64_t now_ms)
{
    uint32_t previous = registry->current;
    registry->current = handle;
    registry->current_since_ms = now_ms;
    registry->selections++;
    return previous;
}

uint32_t cursor_registry_current(const struct cursor_registry *registry)
{
    return registry->current;
}

int32_t cursor_registry_show(struct cursor_registry *registry, int show)
{
    registry->show_counter += show ? 1 : -1;
    return registry->show_counter;
}

int cursor_registry_visible(const struct cursor_registry *registry)
{
    return registry->show_counter >= 0;
}

int cursor_registry_overlay(const struct cursor_registry *registry, uint64_t now_ms, struct cursor_overlay *out,
                            uint8_t *rgba)
{
    const struct cursor_slot *slot;
    const struct cursor_frame *frame;
    uint32_t index;
    uint64_t elapsed = now_ms > registry->current_since_ms ? now_ms - registry->current_since_ms : 0;
    if (registry->show_counter < 0)
        return 0;
    slot = slot_of(registry, registry->current);
    if (!slot)
        return 0;
    index = cursor_image_frame_at(&slot->image, elapsed);
    frame = &slot->image.frames[index];
    out->width = frame->width;
    out->height = frame->height;
    out->hotspot_x = frame->hotspot_x;
    out->hotspot_y = frame->hotspot_y;
    out->serial = ((uint64_t)registry->selections << 32) ^ ((uint64_t)slot->handle << 8) ^ index;
    memcpy(rgba, frame->rgba, (size_t)frame->width * frame->height * 4u);
    return 1;
}

void cursor_registry_release_all(struct cursor_registry *registry)
{
    for (uint32_t index = 0; index < CURSOR_REGISTRY_CAPACITY; ++index)
        cursor_image_release(&registry->slots[index].image);
    memset(registry, 0, sizeof *registry);
}
