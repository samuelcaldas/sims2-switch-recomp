/* Switch compat: opaque ANativeWindow with inert reference counting and a zero size. */
#ifndef SWITCH_COMPAT_ANDROID_NATIVE_WINDOW_H
#define SWITCH_COMPAT_ANDROID_NATIVE_WINDOW_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ANativeWindow ANativeWindow;

void ANativeWindow_acquire(ANativeWindow *window);
void ANativeWindow_release(ANativeWindow *window);
int32_t ANativeWindow_getWidth(ANativeWindow *window);
int32_t ANativeWindow_getHeight(ANativeWindow *window);

#ifdef __cplusplus
}
#endif

#endif
