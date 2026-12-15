/* SPDX-License-Identifier: BSD-2-Clause
 * Names of Apple's libSystem that Reef's frameworks import and our libSystem.B does not have yet (measured on the closure of
 * Foundation, CoreServices, CFNetwork, libc++ and the Swift runtime, 2026-12-15).  This is a stopgap: each group moves to the
 * library that owns it (libcompiler_rt, libsystem_trace, libsystem_dnssd, libmacho ...) and is removed here.
 * Declared by hand so that it builds without an SDK. */
typedef unsigned long size_t;
extern int *__error(void);
typedef unsigned long u64;
typedef long i64;
typedef unsigned __int128 u128;
typedef __int128 i128;
#define PEAR_EXPORT __attribute__((visibility("default")))

/* ---- libcompiler_rt: 128 bit division (shift and subtract; the compiler must not divide here, it would call these) ---- */
static u128 udivmod(u128 n, u128 d, u128 *rem)
{
	u128 q = 0, r = 0;
	int i;
	if (d == 0) { *rem = 0; return 0; }
	for (i = 127; i >= 0; i--) {
		r = (r << 1) | ((n >> i) & 1);
		if (r >= d) { r -= d; q |= (u128)1 << i; }
	}
	*rem = r;
	return q;
}
PEAR_EXPORT u128 __udivti3(u128 a, u128 b) { u128 r; return udivmod(a, b, &r); }
PEAR_EXPORT u128 __umodti3(u128 a, u128 b) { u128 r; udivmod(a, b, &r); return r; }
PEAR_EXPORT i128 __divti3(i128 a, i128 b)
{
	int neg = (a < 0) != (b < 0);
	u128 r, q = udivmod(a < 0 ? -(u128)a : (u128)a, b < 0 ? -(u128)b : (u128)b, &r);
	return neg ? -(i128)q : (i128)q;
}
PEAR_EXPORT i128 __modti3(i128 a, i128 b)
{
	u128 r;
	udivmod(a < 0 ? -(u128)a : (u128)a, b < 0 ? -(u128)b : (u128)b, &r);
	return a < 0 ? -(i128)r : (i128)r;
}

/* ---- libsystem_trace: os_log does nothing ---- */
struct os_log_s { int pad; };
static struct os_log_s default_log;
PEAR_EXPORT struct os_log_s _os_log_default;
PEAR_EXPORT void *os_log_create(const char *subsystem, const char *category) { (void)subsystem; (void)category; return &default_log; }
PEAR_EXPORT void _os_log_impl(void *dso, void *log, int type, const char *fmt, unsigned char *buf, unsigned int size) { (void)dso; (void)log; (void)type; (void)fmt; (void)buf; (void)size; }
PEAR_EXPORT void _os_log_error_impl(void *dso, void *log, int type, const char *fmt, unsigned char *buf, unsigned int size) { (void)dso; (void)log; (void)type; (void)fmt; (void)buf; (void)size; }
PEAR_EXPORT int os_log_type_enabled(void *log, int type) { (void)log; (void)type; return 0; }
PEAR_EXPORT int _os_feature_enabled_impl(const char *domain, const char *feature) { (void)domain; (void)feature; return 0; }

/* ---- libsystem_platform / dyld: availability checks say yes ---- */
PEAR_EXPORT int _availability_version_check(unsigned count, const void *versions) { (void)count; (void)versions; return 1; }

/* ---- libsystem_dnssd: no Bonjour yet: every call fails with kDNSServiceErr_Unsupported ---- */
#define DNSS(n) PEAR_EXPORT int n(void) { return -65544; }
DNSS(DNSServiceBrowse) DNSS(DNSServiceConstructFullName) DNSS(DNSServiceProcessResult) DNSS(DNSServiceQueryRecord)
DNSS(DNSServiceRefDeallocate) DNSS(DNSServiceRefSockFD) DNSS(DNSServiceRegister) DNSS(DNSServiceResolve)

/* ---- libmacho: getsectiondata(header, segment, section, &size) ---- */
struct mh64 { unsigned magic, cputype, cpusubtype, filetype, ncmds, sizeofcmds, flags, reserved; };
struct lc { unsigned cmd, cmdsize; };
struct seg64 { unsigned cmd, cmdsize; char segname[16]; u64 vmaddr, vmsize, fileoff, filesize; unsigned maxprot, initprot, nsects, flags; };
struct sect64 { char sectname[16], segname[16]; u64 addr, size; unsigned offset, align, reloff, nreloc, flags, r1, r2, r3; };
static int same(const char *a, const char *b) { int i; for (i = 0; i < 16; i++) { if (a[i] != b[i]) return 0; if (!a[i]) break; } return 1; }
PEAR_EXPORT unsigned char *getsectiondata(const struct mh64 *mh, const char *segname, const char *sectname, size_t *size)
{
	const struct lc *c = (const struct lc *)(mh + 1);
	u64 slide = 0;
	unsigned i, j;
	for (i = 0; i < mh->ncmds; i++, c = (const struct lc *)((const char *)c + c->cmdsize))
		if (c->cmd == 0x19 && same(((const struct seg64 *)c)->segname, "__TEXT")) { slide = (u64)mh - ((const struct seg64 *)c)->vmaddr; break; }
	c = (const struct lc *)(mh + 1);
	for (i = 0; i < mh->ncmds; i++, c = (const struct lc *)((const char *)c + c->cmdsize)) {
		const struct seg64 *s = (const struct seg64 *)c;
		const struct sect64 *t;
		if (c->cmd != 0x19) continue;
		t = (const struct sect64 *)(s + 1);
		for (j = 0; j < s->nsects; j++, t++)
			if (same(t->sectname, sectname) && same(t->segname, segname)) { if (size) *size = t->size; return (unsigned char *)(t->addr + slide); }
	}
	if (size) *size = 0;
	return 0;
}

/* ---- libmacho: the 64 bit variants, same walk ---- */
PEAR_EXPORT unsigned char *getsegmentdata(const struct mh64 *mh, const char *segname, unsigned long *size)
{
	const struct lc *c = (const struct lc *)(mh + 1);
	u64 slide = 0;
	unsigned i;
	for (i = 0; i < mh->ncmds; i++, c = (const struct lc *)((const char *)c + c->cmdsize))
		if (c->cmd == 0x19 && same(((const struct seg64 *)c)->segname, "__TEXT")) { slide = (u64)mh - ((const struct seg64 *)c)->vmaddr; break; }
	c = (const struct lc *)(mh + 1);
	for (i = 0; i < mh->ncmds; i++, c = (const struct lc *)((const char *)c + c->cmdsize)) {
		const struct seg64 *s = (const struct seg64 *)c;
		if (c->cmd == 0x19 && same(s->segname, segname)) { if (size) *size = s->vmsize; return (unsigned char *)(s->vmaddr + slide); }
	}
	if (size) *size = 0;
	return 0;
}
PEAR_EXPORT char *getsectdatafromheader_64(const struct mh64 *mh, const char *segname, const char *sectname, u64 *size)
{
	size_t n = 0;
	unsigned char *p = getsectiondata(mh, segname, sectname, &n);
	if (size) *size = n;
	return (char *)p;
}

/* ---- libsystem_c: aliases and small functions that the build of libsystem_c leaves out ---- */
extern int select_ext(int, void *, void *, void *, void *) __asm__("_select$DARWIN_EXTSN");
PEAR_EXPORT int select(int n, void *r, void *w, void *e, void *tv) { return select_ext(n, r, w, e, tv); }
extern char *realpath_plain(const char *, char *) __asm__("_realpath");
PEAR_EXPORT char *realpath_ext(const char *p, char *r) __asm__("_realpath$DARWIN_EXTSN");
char *realpath_ext(const char *p, char *r) { return realpath_plain(p, r); }
PEAR_EXPORT void memset_pattern16(void *b, const void *pat, size_t len)
{
	unsigned char *d = b; const unsigned char *p = pat; size_t i;
	for (i = 0; i < len; i++) d[i] = p[i & 15];
}
PEAR_EXPORT long double nearbyintl(long double x) { extern long double rintl(long double); return rintl(x); }
PEAR_EXPORT void syslog(int pri, const char *fmt, ...) { (void)pri; (void)fmt; }

/* ---- things that do nothing and say so ---- */
PEAR_EXPORT int os_variant_allows_internal_security_policies(const char *s) { (void)s; return 0; }
PEAR_EXPORT int os_variant_has_internal_diagnostics(const char *s) { (void)s; return 0; }
PEAR_EXPORT int sandbox_check(int pid, const char *op, int type, ...) { (void)pid; (void)op; (void)type; return 0; }

/* ---- libsystem_info (83 of 431 exports so far): the user and group database says "not found", the resolver fails ---- */
PEAR_EXPORT void *getpwuid(unsigned uid) { (void)uid; return 0; }
PEAR_EXPORT void *getpwnam(const char *n) { (void)n; return 0; }
PEAR_EXPORT void *getgrgid(unsigned gid) { (void)gid; return 0; }
PEAR_EXPORT int getpwuid_r(unsigned uid, void *pw, char *buf, size_t len, void **res) { (void)uid; (void)pw; (void)buf; (void)len; *res = 0; return 0; }
PEAR_EXPORT int getaddrinfo(const char *h, const char *s, const void *hints, void **res) { (void)h; (void)s; (void)hints; *res = 0; return 4; }
PEAR_EXPORT void freeaddrinfo(void *ai) { (void)ai; }
PEAR_EXPORT int getnameinfo(const void *sa, unsigned len, char *h, unsigned hl, char *s, unsigned sl, int fl) { (void)sa; (void)len; (void)h; (void)hl; (void)s; (void)sl; (void)fl; return 4; }
PEAR_EXPORT const char *inet_ntop(int af, const void *src, char *dst, unsigned size)
{
	const unsigned char *a = src; char tmp[16]; int i, n = 0;
	if (af != 2) { *__error() = 47; return 0; }
	for (i = 0; i < 4; i++) { int v = a[i]; if (v >= 100) tmp[n++] = '0' + v / 100; if (v >= 10) tmp[n++] = '0' + v / 10 % 10; tmp[n++] = '0' + v % 10; if (i < 3) tmp[n++] = '.'; }
	if ((unsigned)n + 1 > size) { *__error() = 28; return 0; }
	for (i = 0; i < n; i++) dst[i] = tmp[i];
	dst[n] = 0;
	return dst;
}
PEAR_EXPORT int inet_pton(int af, const char *s, void *dst)
{
	unsigned char *o = dst; int part = 0, val = 0, digits = 0;
	if (af != 2) { *__error() = 47; return -1; }
	for (;; s++) {
		if (*s >= '0' && *s <= '9') { val = val * 10 + (*s - '0'); if (val > 255 || ++digits > 3) return 0; }
		else if ((*s == '.' || *s == 0) && digits) { if (part > 3) return 0; o[part++] = (unsigned char)val; val = 0; digits = 0; if (*s == 0) break; }
		else return 0;
	}
	return part == 4;
}

/* ---- Linux names that CoreServices imports ---- */
PEAR_EXPORT long inotify_init1(int flags) { (void)flags; *__error() = 78; return -1; }
PEAR_EXPORT long inotify_add_watch(int fd, const char *p, unsigned mask) { (void)fd; (void)p; (void)mask; *__error() = 78; return -1; }
PEAR_EXPORT long inotify_rm_watch(int fd, int wd) { (void)fd; (void)wd; *__error() = 78; return -1; }

/* ---- libcommonCrypto, libcopyfile: not built yet.  A wrong hash is worse than a crash: these stop the program with a message. ---- */
extern void reef_report_unsupported(const char *);
#define LOUD(n) PEAR_EXPORT long n(void) { reef_report_unsupported(#n " (libcommonCrypto/libcopyfile is not in our libSystem yet)"); return 0; }
LOUD(CCHmacInit) LOUD(CCHmacUpdate) LOUD(CCHmacFinal) LOUD(CC_MD4) LOUD(CC_MD5) LOUD(CC_SHA1) LOUD(CC_SHA256)
LOUD(copyfile) LOUD(fcopyfile) LOUD(copyfile_state_alloc) LOUD(copyfile_state_free)
PEAR_EXPORT int statvfs(const char *p, void *buf) { (void)p; (void)buf; *__error() = 78; return -1; }

/* ---- what our libdispatch (linked with dynamic lookup) wants from libsystem_kernel, libsystem_c and libsystem_trace ---- */
PEAR_EXPORT int host_get_special_port(unsigned host, int node, int which, unsigned *port) { (void)host; (void)node; (void)which; if (port) *port = 0; return 5; }
PEAR_EXPORT void _os_assumes_log(unsigned long code) { (void)code; }
extern void syslog_ext(int, const char *, ...) __asm__("_syslog$DARWIN_EXTSN");
PEAR_EXPORT void syslog_ext(int pri, const char *fmt, ...) { (void)pri; (void)fmt; }
PEAR_EXPORT void vsyslog(int pri, const char *fmt, void *ap) { (void)pri; (void)fmt; (void)ap; }
