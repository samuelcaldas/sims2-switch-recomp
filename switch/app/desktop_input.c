/* desktop_input: USB mouse and keyboard to runtime calls. See desktop_input.h.
 * Port of the mouse, wheel and key parts of android/app/src/org/sims2/port/DesktopInput.java. */
#include "desktop_input.h"

#include <math.h>
#include <string.h>

struct modifier_rule {
    uint32_t mask;
    unsigned left_vk;
    unsigned right_vk; /* equal to left_vk for the Alt keys, which have one mask bit per side */
};

static const struct modifier_rule modifier_rules[] = {
    {DESKTOP_MODIFIER_CONTROL, DESKTOP_VK_LEFT_CONTROL, DESKTOP_VK_RIGHT_CONTROL},
    {DESKTOP_MODIFIER_SHIFT, DESKTOP_VK_LEFT_SHIFT, DESKTOP_VK_RIGHT_SHIFT},
    {DESKTOP_MODIFIER_LEFT_ALT, DESKTOP_VK_LEFT_ALT, DESKTOP_VK_LEFT_ALT},
    {DESKTOP_MODIFIER_RIGHT_ALT, DESKTOP_VK_RIGHT_ALT, DESKTOP_VK_RIGHT_ALT}};

static bool bit_is_set(const uint64_t *words, unsigned index)
{
    return ((words[index / 64] >> (index % 64)) & 1u) != 0;
}

static void write_bit(uint64_t *words, unsigned index, bool value)
{
    uint64_t mask = 1ull << (index % 64);
    words[index / 64] = value ? (words[index / 64] | mask) : (words[index / 64] & ~mask);
}

static bool is_modifier_key(unsigned vk)
{
    return vk >= DESKTOP_VK_LEFT_SHIFT && vk <= DESKTOP_VK_RIGHT_ALT;
}

static void collect_usage_key(const struct desktop_frame *frame, unsigned usage, uint64_t *wanted)
{
    unsigned vk = desktop_virtual_key(usage);
    if (vk != 0 && bit_is_set(frame->key_bits, usage))
        write_bit(wanted, vk, true);
}

/* A modifier in the mask whose side-specific key is not in the key set is sent as its left key. */
static void add_modifier_fallback(const struct modifier_rule *rule, uint32_t modifiers, uint64_t *wanted)
{
    bool side_known = bit_is_set(wanted, rule->left_vk) || bit_is_set(wanted, rule->right_vk);
    if ((modifiers & rule->mask) != 0 && !side_known)
        write_bit(wanted, rule->left_vk, true);
}

static void collect_keys(const struct desktop_frame *frame, uint64_t *wanted)
{
    if (!frame->keyboard_connected)
        return;
    for (unsigned usage = 0; usage < DESKTOP_KEY_COUNT; ++usage)
        collect_usage_key(frame, usage, wanted);
    for (size_t index = 0; index < sizeof modifier_rules / sizeof modifier_rules[0]; ++index)
        add_modifier_fallback(&modifier_rules[index], frame->modifiers, wanted);
}

/* Send one edge of one key when the held set and the wanted set differ for it. */
static unsigned change_key(struct desktop_input *input, const uint64_t *wanted, unsigned vk, bool modifiers,
                           bool down)
{
    bool wants = bit_is_set(wanted, vk), holds = bit_is_set(input->held_keys, vk);
    if (is_modifier_key(vk) != modifiers || wants != down || holds == down)
        return 0;
    write_bit(input->held_keys, vk, down);
    input->sink.key(input->sink.user, vk, down);
    return DESKTOP_SOURCE_KEYBOARD;
}

static unsigned diff_keys(struct desktop_input *input, const uint64_t *wanted, bool modifiers, bool down)
{
    unsigned sources = 0;
    for (unsigned vk = 1; vk < DESKTOP_KEY_COUNT; ++vk)
        sources |= change_key(input, wanted, vk, modifiers, down);
    return sources;
}

/* Modifiers go down first and up last so a chord in one frame reaches the game in a usable order. */
static unsigned apply_keys(struct desktop_input *input, const uint64_t *wanted)
{
    unsigned sources = diff_keys(input, wanted, true, true);
    sources |= diff_keys(input, wanted, false, true);
    sources |= diff_keys(input, wanted, false, false);
    return sources | diff_keys(input, wanted, true, false);
}

static unsigned update_keyboard(struct desktop_input *input, const struct desktop_frame *frame)
{
    uint64_t wanted[DESKTOP_KEY_WORDS] = {0};
    collect_keys(frame, wanted);
    return apply_keys(input, wanted);
}

static unsigned release_keyboard(struct desktop_input *input)
{
    uint64_t wanted[DESKTOP_KEY_WORDS] = {0};
    return apply_keys(input, wanted);
}

static float clamp_symmetric(float value, float limit)
{
    if (value > limit)
        return limit;
    return value < -limit ? -limit : value;
}

/* Add `amount` to the carried fraction; return the whole part and keep the fraction in `rest`. */
static int take_whole(float *rest, float amount)
{
    float total = clamp_symmetric(*rest + amount, DESKTOP_MOVE_LIMIT);
    int whole = (int)total;
    *rest = total - (float)whole;
    return whole;
}

static unsigned move_pointer(struct desktop_input *input, const struct desktop_frame *frame)
{
    int dx = take_whole(&input->rest_x, (float)frame->mouse_dx * input->mouse_sensitivity);
    int dy = take_whole(&input->rest_y, (float)frame->mouse_dy * input->mouse_sensitivity);
    if (dx == 0 && dy == 0)
        return 0;
    input->sink.mouse_move(input->sink.user, dx, dy);
    return DESKTOP_SOURCE_MOUSE;
}

static unsigned change_button(struct desktop_input *input, uint32_t wanted, int button)
{
    uint32_t bit = 1u << button;
    bool down = (wanted & bit) != 0;
    if (down == ((input->held_buttons & bit) != 0))
        return 0;
    input->held_buttons = (input->held_buttons & ~bit) | (wanted & bit);
    input->sink.mouse_button(input->sink.user, button, down);
    return DESKTOP_SOURCE_MOUSE;
}

static unsigned change_buttons(struct desktop_input *input, uint32_t wanted)
{
    unsigned sources = 0;
    for (int button = 0; button < DESKTOP_MOUSE_BUTTON_COUNT; ++button)
        sources |= change_button(input, wanted, button);
    return sources;
}

/* DesktopInput.pointer ACTION_SCROLL: accumulate, clamp to +-32767, send the whole part, keep the rest. */
static unsigned turn_wheel(struct desktop_input *input, float detents)
{
    float amount = isfinite(detents) ? detents * DESKTOP_WHEEL_UNITS_PER_DETENT : 0.0f;
    float total = input->rest_wheel + clamp_symmetric(amount, DESKTOP_MOVE_LIMIT);
    int units = (int)clamp_symmetric(total, DESKTOP_WHEEL_LIMIT);
    input->rest_wheel = total - (float)units;
    if (units == 0)
        return 0;
    input->sink.mouse_wheel(input->sink.user, units);
    return DESKTOP_SOURCE_MOUSE;
}

static unsigned release_mouse(struct desktop_input *input)
{
    unsigned sources = change_buttons(input, 0);
    input->rest_x = input->rest_y = input->rest_wheel = 0.0f;
    return sources;
}

static unsigned update_mouse(struct desktop_input *input, const struct desktop_frame *frame)
{
    unsigned sources;
    if (!frame->mouse_connected)
        return release_mouse(input);
    sources = move_pointer(input, frame);
    sources |= change_buttons(input, frame->mouse_buttons & DESKTOP_MOUSE_BUTTON_MASK);
    return sources | turn_wheel(input, frame->wheel_detents);
}

void desktop_input_init(struct desktop_input *input, struct desktop_sink sink, float mouse_sensitivity)
{
    memset(input, 0, sizeof *input);
    input->sink = sink;
    input->mouse_sensitivity = isfinite(mouse_sensitivity) && mouse_sensitivity > 0.0f
        ? mouse_sensitivity : DESKTOP_MOUSE_SENSITIVITY;
}

unsigned desktop_input_update(struct desktop_input *input, const struct desktop_frame *frame)
{
    return update_mouse(input, frame) | update_keyboard(input, frame);
}

unsigned desktop_input_release(struct desktop_input *input)
{
    return release_mouse(input) | release_keyboard(input);
}
