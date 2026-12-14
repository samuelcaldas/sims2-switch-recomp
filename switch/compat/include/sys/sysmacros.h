/* Switch compat: major() and minor(), which the pinned newlib lacks (it has no <sys/sysmacros.h>).
 * Only android/host/files.c reads them, to compare the device of a package with the entries of /proc/self/maps
 * (package_move_created_copy, Downloads packages). Horizon has no /proc, so that comparison never matches there;
 * the encoding is the Linux one for a 32-bit dev_t. */
#ifndef SWITCH_COMPAT_SYS_SYSMACROS_H
#define SWITCH_COMPAT_SYS_SYSMACROS_H

#ifndef major
#define major(device) ((unsigned)(((device) >> 8) & 0xfffu))
#endif
#ifndef minor
#define minor(device) ((unsigned)(((device) & 0xffu) | (((device) >> 12) & 0xfff00u)))
#endif

#endif
