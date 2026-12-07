/* Host check for cursor_registry: handles for decoded cursors, the current cursor, the ShowCursor counter and
 * the picture the overlay should draw. Images are built by hand; no game file is read. */
#include <stdlib.h>
#include <string.h>

#include "check_support.h"
#include "cursor_registry.h"

static struct cursor_image still_image(uint8_t shade, int32_t hot_x, int32_t hot_y)
{
    struct cursor_image image = {0};
    image.frames = calloc(1, sizeof *image.frames);
    image.frame_count = 1;
    image.frames[0].width = 2;
    image.frames[0].height = 1;
    image.frames[0].hotspot_x = hot_x;
    image.frames[0].hotspot_y = hot_y;
    image.frames[0].rgba = calloc(8, 1);
    memset(image.frames[0].rgba, shade, 8);
    return image;
}

static struct cursor_image blinking_image(void)
{
    struct cursor_image image = {0};
    image.frames = calloc(2, sizeof *image.frames);
    image.frame_count = 2;
    for (int index = 0; index < 2; ++index) {
        image.frames[index].width = 2;
        image.frames[index].height = 1;
        image.frames[index].rgba = calloc(8, 1);
        memset(image.frames[index].rgba, index ? 200 : 100, 8);
    }
    image.steps = calloc(2, sizeof *image.steps);
    image.step_count = 2;
    image.steps[0].frame = 0; image.steps[0].jiffies = 6;
    image.steps[1].frame = 1; image.steps[1].jiffies = 6;
    image.total_jiffies = 12;
    return image;
}

static void a_new_registry_wants_no_cursor(void)
{
    struct cursor_registry registry;
    struct cursor_overlay overlay;
    uint8_t pixels[CURSOR_REGISTRY_PIXEL_BYTES];
    cursor_registry_init(&registry);
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 0);
    CHECK_EQ(cursor_registry_current(&registry), 0);
    cursor_registry_release_all(&registry);
}

static void added_cursors_get_distinct_nonzero_handles_and_can_be_found(void)
{
    struct cursor_registry registry;
    struct cursor_image first = still_image(10, 0, 0), second = still_image(20, 0, 0);
    uint32_t one, two;
    cursor_registry_init(&registry);
    one = cursor_registry_add(&registry, &first);
    two = cursor_registry_add(&registry, &second);
    CHECK(one != 0);
    CHECK(two != 0);
    CHECK(one != two);
    CHECK(first.frames == NULL); /* ownership moved into the registry */
    CHECK(cursor_registry_knows(&registry, one));
    CHECK(!cursor_registry_knows(&registry, 0));
    CHECK(!cursor_registry_knows(&registry, 0x12345678u));
    cursor_registry_release_all(&registry);
}

static void the_registry_refuses_cursors_when_full(void)
{
    struct cursor_registry registry;
    uint32_t handle = 1;
    cursor_registry_init(&registry);
    for (unsigned index = 0; index < CURSOR_REGISTRY_CAPACITY; ++index) {
        struct cursor_image image = still_image(1, 0, 0);
        handle = cursor_registry_add(&registry, &image);
        CHECK(handle != 0);
    }
    {
        struct cursor_image image = still_image(1, 0, 0);
        CHECK_EQ(cursor_registry_add(&registry, &image), 0);
        CHECK(image.frames != NULL); /* a refused image stays with the caller */
        cursor_image_release(&image);
    }
    CHECK(cursor_registry_remove(&registry, handle));
    {
        struct cursor_image image = still_image(1, 0, 0);
        CHECK(cursor_registry_add(&registry, &image) != 0);
    }
    cursor_registry_release_all(&registry);
}

static void set_current_returns_the_previous_handle(void)
{
    struct cursor_registry registry;
    struct cursor_image first = still_image(10, 0, 0), second = still_image(20, 0, 0);
    uint32_t one, two;
    cursor_registry_init(&registry);
    one = cursor_registry_add(&registry, &first);
    two = cursor_registry_add(&registry, &second);
    CHECK_EQ(cursor_registry_set_current(&registry, one, 0), 0);
    CHECK_EQ(cursor_registry_set_current(&registry, two, 0), one);
    CHECK_EQ(cursor_registry_current(&registry), two);
    CHECK_EQ(cursor_registry_set_current(&registry, 0, 0), two);
    CHECK_EQ(cursor_registry_current(&registry), 0);
    cursor_registry_release_all(&registry);
}

static void the_overlay_shows_the_current_cursor_with_its_hotspot(void)
{
    struct cursor_registry registry;
    struct cursor_image image = still_image(77, 1, 0);
    struct cursor_overlay overlay;
    uint8_t pixels[CURSOR_REGISTRY_PIXEL_BYTES];
    uint32_t handle;
    cursor_registry_init(&registry);
    handle = cursor_registry_add(&registry, &image);
    cursor_registry_set_current(&registry, handle, 0);
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 1);
    CHECK_EQ(overlay.width, 2);
    CHECK_EQ(overlay.height, 1);
    CHECK_EQ(overlay.hotspot_x, 1);
    CHECK_EQ(overlay.hotspot_y, 0);
    CHECK_EQ(pixels[0], 77);
    CHECK_EQ(pixels[7], 77);
    cursor_registry_release_all(&registry);
}

static void show_cursor_follows_the_win32_counter_and_hides_the_overlay_below_zero(void)
{
    struct cursor_registry registry;
    struct cursor_image image = still_image(5, 0, 0);
    struct cursor_overlay overlay;
    uint8_t pixels[CURSOR_REGISTRY_PIXEL_BYTES];
    uint32_t handle;
    cursor_registry_init(&registry);
    handle = cursor_registry_add(&registry, &image);
    cursor_registry_set_current(&registry, handle, 0);
    CHECK(cursor_registry_visible(&registry));
    CHECK_EQ(cursor_registry_show(&registry, 0), -1); /* hide: counter 0 -> -1 */
    CHECK(!cursor_registry_visible(&registry));
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 0);
    CHECK_EQ(cursor_registry_show(&registry, 0), -2);
    CHECK_EQ(cursor_registry_show(&registry, 1), -1);
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 0);
    CHECK_EQ(cursor_registry_show(&registry, 1), 0);
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 1);
    cursor_registry_release_all(&registry);
}

static void a_removed_or_unknown_current_cursor_shows_nothing(void)
{
    struct cursor_registry registry;
    struct cursor_image image = still_image(5, 0, 0);
    struct cursor_overlay overlay;
    uint8_t pixels[CURSOR_REGISTRY_PIXEL_BYTES];
    uint32_t handle;
    cursor_registry_init(&registry);
    handle = cursor_registry_add(&registry, &image);
    CHECK_EQ(cursor_registry_set_current(&registry, handle, 0), 0);
    CHECK(cursor_registry_remove(&registry, handle));
    CHECK(!cursor_registry_remove(&registry, handle)); /* second removal says no */
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 0);
    CHECK_EQ(cursor_registry_current(&registry), 0); /* removing the current one clears it */
    cursor_registry_set_current(&registry, 0x00020001u, 0); /* an OS cursor the registry never loaded */
    CHECK_EQ(cursor_registry_overlay(&registry, 0, &overlay, pixels), 0);
    cursor_registry_release_all(&registry);
}

static void the_picture_serial_changes_with_the_cursor_and_the_animation_frame(void)
{
    struct cursor_registry registry;
    struct cursor_image still = still_image(1, 0, 0), blink = blinking_image();
    struct cursor_overlay a, b, c, d;
    uint8_t pixels[CURSOR_REGISTRY_PIXEL_BYTES];
    uint32_t still_handle, blink_handle;
    cursor_registry_init(&registry);
    still_handle = cursor_registry_add(&registry, &still);
    blink_handle = cursor_registry_add(&registry, &blink);
    cursor_registry_set_current(&registry, still_handle, 0);
    cursor_registry_overlay(&registry, 0, &a, pixels);
    cursor_registry_overlay(&registry, 5000, &b, pixels);
    CHECK_EQ(a.serial, b.serial); /* a still cursor keeps its picture */
    cursor_registry_set_current(&registry, blink_handle, 1000);
    cursor_registry_overlay(&registry, 1000, &a, pixels);
    CHECK(a.serial != b.serial);
    CHECK_EQ(pixels[0], 100);
    cursor_registry_overlay(&registry, 1099, &b, pixels);
    CHECK_EQ(a.serial, b.serial);
    cursor_registry_overlay(&registry, 1100, &c, pixels); /* 6 jiffies = 100 ms later */
    CHECK(c.serial != a.serial);
    CHECK_EQ(pixels[0], 200);
    cursor_registry_set_current(&registry, still_handle, 1200);
    cursor_registry_set_current(&registry, blink_handle, 1300);
    cursor_registry_overlay(&registry, 1300, &d, pixels); /* animation restarts when reselected */
    CHECK_EQ(pixels[0], 100);
    cursor_registry_release_all(&registry);
}

int main(void)
{
    a_new_registry_wants_no_cursor();
    added_cursors_get_distinct_nonzero_handles_and_can_be_found();
    the_registry_refuses_cursors_when_full();
    set_current_returns_the_previous_handle();
    the_overlay_shows_the_current_cursor_with_its_hotspot();
    show_cursor_follows_the_win32_counter_and_hides_the_overlay_below_zero();
    a_removed_or_unknown_current_cursor_shows_nothing();
    the_picture_serial_changes_with_the_cursor_and_the_animation_frame();
    return check_finish("cursor_registry");
}
