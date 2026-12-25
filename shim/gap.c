/* SPDX-License-Identifier: BSD-2-Clause
 * What Reef's frameworks import from libSystem that is Linux only: CoreServices asks for inotify.  Every call fails with ENOSYS.
 * (The stopgaps for Apple's names that stood here on 2026-12-15 are gone: our libSystem.B has them all, and a stub in libSystem.R hid
 * the real function from Reef's frameworks.)  Declared by hand so that it builds without an SDK. */
extern int *__error(void);
#define PEAR_EXPORT __attribute__((visibility("default")))
PEAR_EXPORT long inotify_init1(int flags) { (void)flags; *__error() = 78; return -1; }
PEAR_EXPORT long inotify_add_watch(int fd, const char *p, unsigned mask) { (void)fd; (void)p; (void)mask; *__error() = 78; return -1; }
PEAR_EXPORT long inotify_rm_watch(int fd, int wd) { (void)fd; (void)wd; *__error() = 78; return -1; }
