#include "input.h"
#include "sims2_settings.h"
#include "runtime_fake.h"

struct runtime_counts runtime_counts;
void void_input_screen_size(int *w, int *h) { *w = 1280; *h = 720; }
void void_input_cursor(uint32_t *x, uint32_t *y) { *x = 640; *y = 360; }
void void_input_mouse_move(int x, int y) { (void)x; (void)y; }
void void_input_mouse_warp(int x, int y) { (void)x; (void)y; ++runtime_counts.warps; }
void void_input_mouse_wheel(int delta) { (void)delta; }
void void_input_key(uint32_t key, int down) { (void)key; (void)down; ++runtime_counts.keys; }
void void_input_mouse_button(int button, int down)
{
    (void)button;
    runtime_counts.down += down != 0;
    runtime_counts.up += down == 0;
}
void s2_touch_camera_pointer_intent(void) {}
void s2_touch_camera_contact(int active) { (void)active; }
void s2_touch_cancel_fling(void) {}
int s2_touch_camera(float x, float y, float turn, float zoom, float pitch)
{
    (void)x; (void)y; (void)turn; (void)zoom; (void)pitch;
    ++runtime_counts.cameras;
    return 1;
}
int s2_touch_pan(float x, float y, float to_x, float to_y)
{
    (void)x; (void)y; (void)to_x; (void)to_y;
    return 1;
}
int s2_touch_ui_command(unsigned kind, uint32_t value) { (void)kind; (void)value; return 1; }
int s2_touch_scroll(int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch)
{
    (void)x; (void)y; (void)amount; (void)context; (void)size; (void)epoch;
    return 1;
}
int s2_touch_fling(int x, int y, int amount, unsigned context, uint64_t size, unsigned epoch, uint64_t owner)
{
    (void)owner;
    return s2_touch_scroll(x, y, amount, context, size, epoch);
}
int s2_touch_catalog_info(int x, int y, unsigned context, uint64_t size, unsigned epoch)
{
    return s2_touch_scroll(x, y, 0, context, size, epoch);
}
