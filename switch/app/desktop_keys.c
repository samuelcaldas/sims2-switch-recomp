/* desktop_keys: USB HID usage id to Windows virtual key, the table of DesktopInput.virtualKey().
 * See desktop_input.h. Split from desktop_input.c to keep both modules small. */
#include "desktop_input.h"

#define VK_F1 0x70
#define SPECIAL_KEY_TABLE_SIZE 231 /* usages 0..230 */

/* USB HID usage id -> Windows virtual key, for the keys DesktopInput.virtualKey() maps and that are
 * not a letter, digit 1..9 or F1..F12 run. A zero entry is a key the Java has no mapping for.
 * Usage 49 is the US backslash key (libnx "Pipe"); 50 and 100 are the ISO extra keys and stay
 * unmapped (INFERRED: the Java has no code for them either). Numpad keys other than Enter, Caps
 * Lock, Windows keys and F13+ are likewise unmapped, as in the Java. */
static const uint8_t special_keys[SPECIAL_KEY_TABLE_SIZE] = {
    [39] = '0',
    [40] = 0x0D, /* Return */
    [41] = 0x1B, /* Escape */
    [42] = 0x08, /* Backspace */
    [43] = 0x09, /* Tab */
    [44] = 0x20, /* Space */
    [45] = 0xBD, /* - */
    [46] = 0xBB, /* = (libnx "Plus") */
    [47] = 0xDB, /* [ */
    [48] = 0xDD, /* ] */
    [49] = 0xDC, /* \ (libnx "Pipe") */
    [51] = 0xBA, /* ; */
    [52] = 0xDE, /* ' */
    [53] = 0xC0, /* ` */
    [54] = 0xBC, /* , */
    [55] = 0xBE, /* . */
    [56] = 0xBF, /* / */
    [73] = 0x2D, /* Insert */
    [74] = 0x24, /* Home */
    [75] = 0x21, /* Page Up */
    [76] = 0x2E, /* Delete */
    [77] = 0x23, /* End */
    [78] = 0x22, /* Page Down */
    [79] = 0x27, /* Right */
    [80] = 0x25, /* Left */
    [81] = 0x28, /* Down */
    [82] = 0x26, /* Up */
    [88] = 0x0D, /* numpad Enter */
    [DESKTOP_USAGE_LEFT_CONTROL] = DESKTOP_VK_LEFT_CONTROL,
    [DESKTOP_USAGE_LEFT_SHIFT] = DESKTOP_VK_LEFT_SHIFT,
    [DESKTOP_USAGE_LEFT_ALT] = DESKTOP_VK_LEFT_ALT,
    [DESKTOP_USAGE_RIGHT_CONTROL] = DESKTOP_VK_RIGHT_CONTROL,
    [DESKTOP_USAGE_RIGHT_SHIFT] = DESKTOP_VK_RIGHT_SHIFT,
    [DESKTOP_USAGE_RIGHT_ALT] = DESKTOP_VK_RIGHT_ALT};

unsigned desktop_virtual_key(unsigned usage)
{
    if (usage >= DESKTOP_USAGE_A && usage <= DESKTOP_USAGE_Z)
        return 'A' + (usage - DESKTOP_USAGE_A);
    if (usage >= DESKTOP_USAGE_D1 && usage <= DESKTOP_USAGE_D9)
        return '1' + (usage - DESKTOP_USAGE_D1);
    if (usage >= DESKTOP_USAGE_F1 && usage <= DESKTOP_USAGE_F12)
        return VK_F1 + (usage - DESKTOP_USAGE_F1);
    return usage < SPECIAL_KEY_TABLE_SIZE ? special_keys[usage] : 0;
}
