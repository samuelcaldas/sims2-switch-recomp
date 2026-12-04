/* Switch compat: there are no Android system properties; every lookup is empty. */
#ifndef SWITCH_COMPAT_SYS_SYSTEM_PROPERTIES_H
#define SWITCH_COMPAT_SYS_SYSTEM_PROPERTIES_H

#define PROP_NAME_MAX 32
#define PROP_VALUE_MAX 92

#ifdef __cplusplus
extern "C" {
#endif

/* Writes an empty string to value and returns 0 (length). */
int __system_property_get(const char *name, char *value);

#ifdef __cplusplus
}
#endif

#endif
