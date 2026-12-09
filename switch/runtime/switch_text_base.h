/* The executable's text region starts at ELF address 0, so its runtime base turns a runtime address into an
 * address addr2line and tools/switch_symbolize.py understand. */
#ifndef SWITCH_TEXT_BASE_H
#define SWITCH_TEXT_BASE_H

#include <stdint.h>

/* The base of the region holding this function; 0 when the kernel does not answer. */
uintptr_t switch_text_base(void);

#endif
