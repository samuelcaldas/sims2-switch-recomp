/* Host check for the app-layer probe scenarios: the same chains the probe NRO runs. */
#include "check_support.h"
#include "scenarios.h"

static void check_tap_gives_one_click(void)
{
    struct scenario_counts counts;
    CHECK_EQ(scenario_touch_tap(&counts), 0);
    CHECK_EQ(counts.mouse_buttons_down, 1);
    CHECK_EQ(counts.mouse_buttons_up, 1);
}

static void check_docked_pointer_moves_without_clicks(void)
{
    struct scenario_counts counts;
    CHECK_EQ(scenario_docked_pointer(&counts), 0);
    CHECK(counts.mouse_warps > 10);
    CHECK_EQ(counts.mouse_buttons_down, 0);
}

static void check_pad_camera_emits_camera_events(void)
{
    struct scenario_counts counts;
    CHECK_EQ(scenario_pad_camera(&counts), 0);
    CHECK(counts.cameras > 0);
}

static void check_checksum_is_stable_and_sensitive(void)
{
    struct scenario_counts tap, docked, camera;
    uint32_t first, second;
    scenario_touch_tap(&tap);
    scenario_docked_pointer(&docked);
    scenario_pad_camera(&camera);
    first = scenario_checksum(&tap, &docked, &camera);
    CHECK_EQ(first, scenario_checksum(&tap, &docked, &camera));
    camera.cameras += 1;
    second = scenario_checksum(&tap, &docked, &camera);
    CHECK(first != second);
}

int main(void)
{
    check_tap_gives_one_click();
    check_docked_pointer_moves_without_clicks();
    check_pad_camera_emits_camera_events();
    check_checksum_is_stable_and_sensitive();
    return check_finish("app_layer_scenarios");
}
