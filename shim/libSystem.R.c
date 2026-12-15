/* SPDX-License-Identifier: BSD-2-Clause
 * libSystem.R.dylib: what Reef's frameworks import from libSystem and our libSystem.B does not have.
 *
 * Reef's frameworks (cutefish-reef, BSD-3-Clause, Reion Wong) were built against Reef's own libSystem, which
 * exports 62 names that Apple's libSystem (and so ours) lacks.  The six frameworks that matter (CoreFoundation,
 * Foundation, CoreGraphics, CoreText, AppKit, QuartzCore) and libobjc import only these 15 of them:
 *
 *   epoll_create1 epoll_ctl epoll_wait eventfd eventfd_write ppoll timerfd_create timerfd_settime   (Linux run loop: linux_io.c, over kqueue)
 *   reef_host reef_host_symbol reef_report_unsupported reef_allocate_low                           (host table)
 *   __reef_loader_path __reef_launch_items __reef_opened_as_application                            (host table)
 *
 * `reef_host` is a pointer to a table of function pointers that Reef's loader fills in; the wrappers read it
 * at fixed byte offsets (found by disassembling Reef's libSystem and its users, see docs/SHIM.md):
 *   0x250 host_symbol(library, name)  0x268 allocate_low(size)  0x580 loader path (char *)
 *   0x588 launch items (NULL: none)   0x5d0 report_unsupported(message), does not return
 * Everything else in the table is NULL: a call through it crashes at address 0 and is easy to spot.
 *
 * This file declares what it uses itself so it builds without an SDK (CI builds it on Linux against a stub).
 * The library re-exports /usr/lib/libSystem.B.dylib: tools/reef_patch.py points Reef's load commands here. */
typedef unsigned long size_t;
typedef long ssize_t;
extern int *__error(void);
extern char *getenv(const char *);
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern void *mmap(void *, size_t, int, int, int, long);
extern ssize_t write(int, const void *, size_t);
extern void abort(void) __attribute__((noreturn));
extern size_t strlen(const char *);
extern int strncmp(const char *, const char *, size_t);
extern char *strchr(const char *, int);
extern char *strrchr(const char *, int);
extern void *memset(void *, int, size_t);
extern void *memcpy(void *, const void *, size_t);

#define ENOSYS 78
#define RTLD_LAZY 1
#define RTLD_DEFAULT ((void *)-2)
#define PEAR_EXPORT __attribute__((visibility("default")))

/* ---- Linux names of the run loop (epoll, eventfd, timerfd, ppoll): linux_io.c ---- */

/* ---- the host table ---- */
struct reef_host_table { char bytes[0x800]; };
static struct reef_host_table the_table;
PEAR_EXPORT struct reef_host_table *reef_host = &the_table;

#define SLOT(off) (*(void **)(the_table.bytes + (off)))

static void say(const char *s) { write(2, s, strlen(s)); }

PEAR_EXPORT void reef_report_unsupported(const char *what)
{
	say("reef: unsupported: "); say(what ? what : "(null)"); say("\n");
	abort();
}

/* low memory: a first-fit mmap above 256 MB, below 4 GB (what a 32 bit pointer field can hold) */
PEAR_EXPORT void *reef_allocate_low(size_t size)
{
	unsigned long hint;
	size = (size + 0xfff) & ~0xfffUL;
	for (hint = 0x10000000UL; hint + size < 0xf0000000UL; hint += 0x1000000UL) {
		void *p = mmap((void *)hint, size, 3 /* rw */, 0x1002 /* private anon */, -1, 0);
		if (p == (void *)-1) continue;
		if ((unsigned long)p + size <= 0x100000000UL) return p;
		/* the kernel gave something high: give up this hint (leaks one mapping, rare) */
	}
	return 0;
}

PEAR_EXPORT void *__reef_low_alloc(size_t size) { return reef_allocate_low(size); }   /* libswiftCore's name for the same */

/* library: "@root/host/libreef-appkit-host.so", "libz.so.1", "libicuuc.so.76:libicui18n.so.76" (alternatives).
 * Each name maps to $REEF_HOST_DIR/<basename>.dylib (default /usr/lib/reef-host): the Mach-O build of the library
 * that Reef's Linux host provides (our host for the AppKit table, thirdparty builds for zlib, ICU, ...).
 * "libc.so.6" is the process itself. */
#define NH 32
static struct { char name[96]; void *h; } handles[NH];
static int nhandles;

static void *open_one(const char *alt, size_t len)
{
	char base[96], path[256];
	const char *dir = getenv("REEF_HOST_DIR"), *slash = 0, *p;
	int i;
	for (p = alt; p < alt + len; p++) if (*p == '/') slash = p;
	if (slash) { len -= (size_t)(slash + 1 - alt); alt = slash + 1; }
	if (len == 0 || len >= sizeof base) return 0;
	memcpy(base, alt, len); base[len] = 0;
	if (!strncmp(base, "libc.so", 7)) return RTLD_DEFAULT;
	for (i = 0; i < nhandles; i++) { const char *a = handles[i].name, *b = base; while (*a && *a == *b) a++, b++; if (!*a && !*b) return handles[i].h; }
	if (!dir) dir = "/usr/lib/reef-host";
	{
		size_t dl = strlen(dir);
		if (dl + len + 8 >= sizeof path) return 0;
		memcpy(path, dir, dl); path[dl] = '/'; memcpy(path + dl + 1, base, len); memcpy(path + dl + 1 + len, ".dylib", 7);
	}
	{
		void *h = dlopen(path, RTLD_LAZY);
		if (h && nhandles < NH) { memcpy(handles[nhandles].name, base, len + 1); handles[nhandles].h = h; nhandles++; }
		return h;
	}
}

PEAR_EXPORT void *reef_host_symbol(const char *library, const char *name)
{
	const char *p = library;
	if (!library || !name) return 0;
	for (;;) {
		const char *e = strchr(p, ':');
		size_t len = e ? (size_t)(e - p) : strlen(p);
		void *h = open_one(p, len);
		if (h) { void *s = dlsym(h, name); if (s) return s; }
		if (!e) return 0;
		p = e + 1;
	}
}

PEAR_EXPORT const char *__reef_loader_path(void) { return (const char *)SLOT(0x580); }
PEAR_EXPORT const void *__reef_launch_items(void) { static const char *none[1]; return SLOT(0x588) ? SLOT(0x588) : (void *)none; }
PEAR_EXPORT int __reef_opened_as_application(void) { return SLOT(0x588) != 0; }

/* Apple's libSystem initializer starts libdispatch (which starts libobjc: _os_object_init calls _objc_init); ours does not yet (libsystem/src/libsystem/init.c). */
extern void libdispatch_init(void);

__attribute__((constructor)) static void init(void)
{
	const char *root = getenv("REEF_ROOT");
	SLOT(0x250) = (void *)reef_host_symbol;
	SLOT(0x268) = (void *)reef_allocate_low;
	SLOT(0x580) = (void *)(root ? root : "/");
	SLOT(0x5d0) = (void *)reef_report_unsupported;
	libdispatch_init();
}

/* ---- what Reef's wrapper libraries (libcups, libz, libcurl, libicucore ... ) call when the host does not have a function ---- */
PEAR_EXPORT void reef_bridge_missing(void) { reef_report_unsupported("a function of a host library is missing (reef_host_symbol found nothing: see REEF_HOST_DIR)"); }
PEAR_EXPORT void reef_bridge_unavailable(void) { reef_report_unsupported("a host function is not available here"); }
/* Reef's wrappers ask for the errno of the host function they just called, in Darwin's numbering (on Linux its libSystem translated it).
 * Our host functions are Mach-O code: errno is already Darwin's. */
PEAR_EXPORT int reef_bridge_errno(void) { return *__error(); }
PEAR_EXPORT int reef_bridge_apple_errno(int darwin_errno) { return darwin_errno; }
