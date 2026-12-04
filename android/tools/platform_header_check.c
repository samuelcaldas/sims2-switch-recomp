#include "platform.h"
#include <stdio.h>

int main(void) {
    printf("%s %d%d%d\n", VOID_PLATFORM_NAME, VOID_PLATFORM_IS_ANDROID,
           VOID_PLATFORM_IS_SWITCH, VOID_PLATFORM_IS_DESKTOP);
    return 0;
}
