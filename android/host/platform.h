/* Single source of truth for which platform the host runtime is built for.
 * Exactly one of __ANDROID__ (NDK), __SWITCH__ (devkitA64) or VOID_DESKTOP_TEST
 * (Linux test build) must be defined; anything else is a build-script bug. */
#ifndef VOID_PLATFORM_H
#define VOID_PLATFORM_H

#if defined(__ANDROID__)
#define VOID_PLATFORM_ANDROID_DEFINED 1
#else
#define VOID_PLATFORM_ANDROID_DEFINED 0
#endif
#if defined(__SWITCH__)
#define VOID_PLATFORM_SWITCH_DEFINED 1
#else
#define VOID_PLATFORM_SWITCH_DEFINED 0
#endif
#if defined(VOID_DESKTOP_TEST)
#define VOID_PLATFORM_DESKTOP_DEFINED 1
#else
#define VOID_PLATFORM_DESKTOP_DEFINED 0
#endif

#if (VOID_PLATFORM_ANDROID_DEFINED + VOID_PLATFORM_SWITCH_DEFINED + VOID_PLATFORM_DESKTOP_DEFINED) > 1
#error "platform.h: multiple platforms defined (__ANDROID__, __SWITCH__, VOID_DESKTOP_TEST are mutually exclusive)"
#endif
#if (VOID_PLATFORM_ANDROID_DEFINED + VOID_PLATFORM_SWITCH_DEFINED + VOID_PLATFORM_DESKTOP_DEFINED) == 0
#error "platform.h: no platform defined (expected one of __ANDROID__, __SWITCH__, VOID_DESKTOP_TEST)"
#endif

#define VOID_PLATFORM_IS_ANDROID VOID_PLATFORM_ANDROID_DEFINED
#define VOID_PLATFORM_IS_SWITCH VOID_PLATFORM_SWITCH_DEFINED
#define VOID_PLATFORM_IS_DESKTOP VOID_PLATFORM_DESKTOP_DEFINED

#if VOID_PLATFORM_IS_ANDROID
#define VOID_PLATFORM_NAME "android"
#elif VOID_PLATFORM_IS_SWITCH
#define VOID_PLATFORM_NAME "switch"
#else
#define VOID_PLATFORM_NAME "desktop"
#endif

#endif
