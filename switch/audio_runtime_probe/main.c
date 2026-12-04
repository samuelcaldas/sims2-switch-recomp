#define VOID_MEM_DIAG_IMPL
#include "host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include "mixer.h"

static int16_t arena[AUDIO_RING_FRAMES * AUDIO_CHANNELS];
uintptr_t g_void_guest_base;
int void_mem_diag_enabled;

void void_blocking_begin(void) {}
void void_blocking_end(void) {}
uint64_t void_monotonic_ns(void) { return armTicksToNs(armGetSystemTick()); }

uint32_t void_galloc(uint32_t size)
{
    if (size > sizeof arena)
        return 0;
    g_void_guest_base = (uintptr_t)arena - 0x1000;
    return 0x1000;
}

uint32_t void_md_galloc(uint32_t size, const char *file, unsigned line)
{
    (void)file;
    (void)line;
    return void_galloc(size);
}

_Noreturn void void_fatal(const char *format, ...)
{
    svcOutputDebugString(format, strlen(format));
    exit(1);
}

int main(void)
{
    uint32_t guest = 0;
    void_audio_log_start();
    if (void_audio_open(44100, 44100) != 44100 || !void_audio_wait(20))
        return 1;
    uint32_t provided = void_audio_region(&guest, void_audio_want());
    if (!guest || !provided || provided % 16)
        return 2;
    for (uint32_t index = 0; index < provided * AUDIO_CHANNELS; ++index)
        ((int16_t *)GPTR(guest))[index] = index & 1 ? -2000 : 2000;
    void_audio_commit(provided);
    for (unsigned iteration = 0; iteration < 10 && void_audio_pending_ms(); ++iteration) {
        svcSleepThread(10000000);
        void_audio_wait(0);
    }
    bool drained = !void_audio_pending_ms();
    void_audio_close();
    if (!drained || void_audio_want() || void_audio_pause_state())
        return 3;
    static const char marker[] = "SIMS2_SWITCH_AUDIO_RUNTIME_OK";
    svcOutputDebugString(marker, sizeof marker - 1);
    return 0;
}
