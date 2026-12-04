/* scenarios: scripted end-to-end runs of the Java-port layers against a counting runtime port.
 *
 * Purpose: prove that input_frame -> touch_recognizer / pad_mapper -> input_bridge -> runtime port
 * works as one chain, on the host (tools/check_switch_app_layer.py) and inside the app-layer probe
 * NRO (emulator). The runtime port is a counting fake: the real game runtime is not involved.
 * Pure C, no libnx; time comes from the scripted frames.
 */
#ifndef SWITCH_APP_PROBE_SCENARIOS_H
#define SWITCH_APP_PROBE_SCENARIOS_H

#include <stdint.h>

struct scenario_counts {
    uint32_t mouse_moves, mouse_warps, mouse_buttons_down, mouse_buttons_up, keys, cameras, scrolls;
};

/* One finger taps the centre of a 1280x720 view: expect one button down and one button up. */
int scenario_touch_tap(struct scenario_counts *counts);

/* Docked, left stick held right for one second: expect pointer warps, no touch events. */
int scenario_docked_pointer(struct scenario_counts *counts);

/* Handheld, right stick up: expect camera events. */
int scenario_pad_camera(struct scenario_counts *counts);

/* FNV-1a style checksum of the three scenario count sets, for the marker line. */
uint32_t scenario_checksum(const struct scenario_counts *tap, const struct scenario_counts *docked,
                           const struct scenario_counts *camera);

#endif
