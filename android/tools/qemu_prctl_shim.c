/* prctl for the ARM32 guest-memory probes that tools/check_guest_mem_routing.py runs under qemu-arm.
 *
 * qemu-user hands prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, address, ...) to the host kernel with the guest address, and the
 * host kernel has no mapping there, so the call fails with EINVAL. The ARM32 image window in
 * android/runtime/arm32_image_window.h treats a failed naming as a failed reservation (a window nobody can recognise is
 * never adopted), so every ARM32 probe stopped at "arm32 image window reservation failed". On a device the call works.
 *
 * This file is linked into the qemu-arm probes only. It reports success for PR_SET_VMA, which means that the naming
 * itself is NOT exercised there (nothing reads the names back in these probes), and forwards every other option to the
 * kernel unchanged. */
#include <stdarg.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

/* With 64-bit time_t glibc's header declares prctl under the asm label __prctl_time64. Defining it after that declaration
 * gives this function the same label, so the probes' calls bind here whatever glibc's time_t setting is. */
#define SHIM_PR_SET_VMA 0x53564d41

int prctl(int option, ...)
{
    va_list arguments;
    va_start(arguments, option);
    unsigned long second = va_arg(arguments, unsigned long);
    unsigned long third = va_arg(arguments, unsigned long);
    unsigned long fourth = va_arg(arguments, unsigned long);
    unsigned long fifth = va_arg(arguments, unsigned long);
    va_end(arguments);
    if (option == SHIM_PR_SET_VMA) return 0;
    return (int)syscall(SYS_prctl, option, second, third, fourth, fifth);
}
