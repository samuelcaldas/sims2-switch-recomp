/* The facts of a native CPU exception as one log line. libnx hands the exception handler the fault's pc, far and
 * esr, then ends the process with svcBreak(0, 0, 0): the Atmosphere crash report only shows that break, so these
 * facts exist nowhere else. Pure (no libnx): switch/runtime/switch_exception.c fills the facts and
 * android/tools/switch_milestone_check.c tests the text. */
#ifndef SWITCH_EXCEPTION_DETAIL_H
#define SWITCH_EXCEPTION_DETAIL_H

#include <stddef.h>
#include <stdint.h>

struct switch_exception_facts {
    uint32_t description;    /* ThreadExceptionDump error_desc (ThreadExceptionDesc) */
    uint32_t syndrome;       /* esr */
    uint64_t pc;
    uint64_t fault_address;  /* far */
    uint64_t lr;
    uint64_t sp;
    uint64_t fp;
    uint64_t guest_base;     /* g_void_guest_base, 0 when no guest window is bound */
    uint64_t module_base;    /* the executable's text base: pc - module_base is an ELF address */
};

/* "desc=0x<h> esr=0x<h> pc=0x<h> far=0x<h> guest=0x<8 hex>|none lr=0x<h> sp=0x<h> fp=0x<h> base=0x<h>".
 * guest is far minus the window base when far lies inside the 4 GiB guest window (a guest memory access that
 * faulted), else none. Returns the length, or 0 (buffer emptied) when it does not fit. */
size_t switch_exception_detail(char *buffer, size_t capacity, const struct switch_exception_facts *facts);

#endif
