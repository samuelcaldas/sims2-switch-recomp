/* Switch compat: dynamic loading does not exist on Switch homebrew; every call reports "unavailable". */
#ifndef SWITCH_COMPAT_DLFCN_H
#define SWITCH_COMPAT_DLFCN_H

#ifdef __cplusplus
extern "C" {
#endif

#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_GLOBAL 0x100
#define RTLD_LOCAL 0
#define RTLD_DEFAULT ((void *)0)
#define RTLD_NEXT ((void *)-1)

typedef struct {
    const char *dli_fname;
    void *dli_fbase;
    const char *dli_sname;
    void *dli_saddr;
} Dl_info;

void *compat_dlopen(const char *path, int flags);
void *compat_dlsym(void *handle, const char *name);
int compat_dladdr(const void *address, Dl_info *info);
char *compat_dlerror(void);

#ifdef __cplusplus
}
#endif

#define dlopen compat_dlopen
#define dlsym compat_dlsym
#define dladdr compat_dladdr
#define dlerror compat_dlerror

#endif
