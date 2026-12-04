/* Minimal guest ABI for the probe's COM calls. The game runtime has its own
 * allocator, thunk dispatcher and scheduler. The probe uses one caller. */
#define VOID_MEM_DIAG_IMPL
#include "host.h"

enum { arena_size = 2 * 1024 * 1024, guest_start = 0x10000, thunk_count = 1024 };
static _Alignas(16) uint8_t arena[arena_size];
static uint32_t allocated;
static void_fn thunks[thunk_count];
static uint32_t thunk_used;
uintptr_t g_void_guest_base;
recomp_machine_t g_m;
uint32_t g_icall_from[ICALL_TRACE_SIZE];
uint32_t g_icall_trace_idx;
void (*recomp_yield_hook)(void);
int void_verbose;
int void_mem_diag_enabled;

extern const void_shim __start_void_shims[], __stop_void_shims[];

void void_log(const char *format, ...)
{
    char line[512];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof line, format, arguments);
    va_end(arguments);
    switch_gles_report(line);
}

_Noreturn void void_fatal(const char *format, ...)
{
    char line[512];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof line, format, arguments);
    va_end(arguments);
    void_log("SIMS2_SWITCH_GLES_FAIL runtime %s", line);
    exit(1);
}

uint32_t void_galloc(uint32_t size)
{
    if (size > arena_size - allocated)
        void_fatal("guest arena exhausted");
    g_void_guest_base = (uintptr_t)arena - guest_start;
    uint32_t address = guest_start + allocated;
    allocated += (size + 15u) & ~15u;
    return address;
}

void void_gfree(uint32_t address) { (void)address; }

uint32_t void_gstrdup(const char *text)
{
    size_t size = strlen(text) + 1;
    uint32_t address = void_galloc(size);
    memcpy(GPTR(address), text, size);
    return address;
}

uint32_t void_md_galloc(uint32_t size, const char *file, unsigned line)
{
    (void)file; (void)line;
    return void_galloc(size);
}

uint32_t void_md_gstrdup(const char *text, const char *file, unsigned line)
{
    (void)file; (void)line;
    return void_gstrdup(text);
}

int void_vm_readable(uint32_t address, uint32_t size)
{
    return address >= guest_start && address - guest_start <= allocated &&
           size <= allocated - (address - guest_start);
}

int void_vm_writable(uint32_t address, uint32_t size)
{
    return void_vm_readable(address, size);
}

uint32_t void_thunk(void_fn function, const char *name)
{
    free((void *)name);
    if (thunk_used == thunk_count)
        void_fatal("thunk table exhausted");
    thunks[thunk_used++] = function;
    return thunk_used;
}

const void_shim *void_shim_find(const char *dll, const char *name, uint32_t ordinal)
{
    for (const void_shim *shim = __start_void_shims; shim < __stop_void_shims; ++shim)
        if (!strcmp(shim->dll, dll) && shim->ordinal == ordinal &&
            ((!name && !shim->name) || (name && shim->name && !strcmp(shim->name, name))))
            return shim;
    return NULL;
}

uint32_t void_call_guest(uint32_t address, int count, const uint32_t *args, int pops)
{
    (void)pops;
    if (!address || address > thunk_used)
        void_fatal("unexpected guest call %08x", (unsigned)address);
    uint32_t previous_stack = g_esp;
    g_esp = void_galloc((count + 1) * sizeof(uint32_t));
    if (count)
        memcpy(GPTR(g_esp + 4), args, count * sizeof(uint32_t));
    thunks[address - 1]();
    g_esp = previous_stack;
    return g_eax;
}

void void_lift_trap(uint32_t address, const char *instruction)
{
    void_fatal("guest trap at %08x: %s", (unsigned)address, instruction);
}

void void_x87_push(double value) { (void)value; void_fatal("unexpected x87 call"); }

char *void_astr_utf8(uint32_t address) { return address ? strdup(GPTR(address)) : NULL; }
char *void_wstr_utf8(uint32_t address) { (void)address; void_fatal("unexpected UTF-16 call"); }
uint32_t void_utf8_to_ga(const char *text, uint32_t address, uint32_t size)
{
    (void)text; (void)address; (void)size;
    void_fatal("unexpected guest string output");
}
