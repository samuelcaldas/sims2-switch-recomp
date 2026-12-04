/* text_input_swkbd: text_input over the libnx software keyboard (swkbd applet).
 *
 * COMPILE-CHECKED ONLY under devkitA64 (tools/check_switch_swkbd_compile.py). UNVERIFIED: that the
 * applet opens while this app runs as a homebrew takeover (applet-mode launch); behaviour in
 * the emulator; the result code for a player cancel (every non-success result is reported as
 * TEXT_INPUT_FAILED, which callers treat the same as a cancel); behaviour on hardware. */
#ifndef SWITCH_APP_TEXT_INPUT_SWKBD_H
#define SWITCH_APP_TEXT_INPUT_SWKBD_H

#include "text_input.h"

/* Interface backed by swkbd. Each request creates, shows and closes one SwkbdConfig. */
struct text_input text_input_swkbd_interface(void);

#endif
