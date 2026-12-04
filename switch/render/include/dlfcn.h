#ifndef SWITCH_RENDER_DLFCN_H
#define SWITCH_RENDER_DLFCN_H

#define RTLD_NOW 2
#define RTLD_LOCAL 0

typedef struct { const char *dli_fname; } Dl_info;
int dladdr(const void *address, Dl_info *info);
const char *dlerror(void);
void *dlopen(const char *path, int flags);
void *dlsym(void *library, const char *name);

#endif
