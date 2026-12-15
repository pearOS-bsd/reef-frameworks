/* SPDX-License-Identifier: BSD-2-Clause
 * epoll, eventfd, timerfd and ppoll for Reef's CoreFoundation run loop, over kqueue, pipe and poll.
 *
 * Reef's CoreFoundation is swift-corelibs built with -D__linux__: its run loop (___CFRunLoopCopyMode, ___CFArmNextTimerInMode,
 * ___CFRunLoopServiceFileDescriptors) calls these Linux functions with Linux's numbers and its packed `struct epoll_event`
 * (events at byte 0, data at byte 4: 12 bytes).  The patched copy of Reef's CoreFoundation keeps those calls; they land here.
 *   epoll_create1  -> kqueue()
 *   epoll_ctl      -> kevent(EVFILT_READ / EVFILT_WRITE), EPOLLET = EV_CLEAR, EPOLLONESHOT = EV_ONESHOT, data kept in udata
 *   epoll_wait     -> kevent() with a timeout
 *   eventfd        -> a pipe (read end is the descriptor, the write end is looked up in a table), 8 byte counters
 *   timerfd_*      -> a kqueue with one EVFILT_TIMER: it becomes readable when the timer fires, so epoll can watch it (nested kqueue)
 *   ppoll          -> poll(); the signal mask is ignored
 * Reef's clock number 8 (timerfd_create) is the Darwin CLOCK_UPTIME_RAW, in nanoseconds.
 * Declared by hand so that it builds without an SDK. */
typedef unsigned long size_t;
typedef long ssize_t;
typedef unsigned long u64;
typedef long i64;
typedef unsigned int u32;
typedef unsigned short u16;
typedef short i16;
#define PEAR_EXPORT __attribute__((visibility("default")))

extern int *__error(void);
extern int kqueue(void);
extern int kevent(int, const void *, int, void *, int, const void *);
extern int pipe(int *);
extern int fcntl(int, int, ...);
extern int close(int);
extern ssize_t write(int, const void *, size_t);
extern int poll(void *, unsigned, int);
extern int clock_gettime(int, void *);

struct kev { size_t ident; i16 filter; u16 flags; u32 fflags; i64 data; void *udata; };
struct ts { i64 sec; i64 nsec; };
struct __attribute__((packed)) epoll_event { u32 events; u64 data; };

#define EVFILT_READ (-1)
#define EVFILT_WRITE (-2)
#define EVFILT_TIMER (-7)
#define EV_ADD 0x1
#define EV_DELETE 0x2
#define EV_ENABLE 0x4
#define EV_ONESHOT 0x10
#define EV_CLEAR 0x20
#define EV_EOF 0x8000
#define EV_ERROR 0x4000
#define NOTE_NSECONDS 0x4
#define EPOLLIN 0x1
#define EPOLLOUT 0x4
#define EPOLLERR 0x8
#define EPOLLHUP 0x10
#define EPOLLONESHOT 0x40000000u
#define EPOLLET 0x80000000u
#define ENOSYS 78
#define EINVAL 22
#define ENOENT 2
#define EBADF 9
#define F_SETFD 2
#define F_SETFL 4
#define FD_CLOEXEC 1
#define O_NONBLOCK 4
#define CLOCK_UPTIME_RAW 8

PEAR_EXPORT int epoll_create1(int flags)
{
	int fd = kqueue();
	if (fd >= 0 && (flags & 0x80000)) fcntl(fd, F_SETFD, FD_CLOEXEC);
	return fd;
}

static void ev(struct kev *k, int fd, int filter, int flags, void *udata)
{
	k->ident = (size_t)fd; k->filter = (i16)filter; k->flags = (u16)flags; k->fflags = 0; k->data = 0; k->udata = udata;
}

PEAR_EXPORT int epoll_ctl(int epfd, int op, int fd, struct epoll_event *e)
{
	struct kev k[2];
	int n = 0, r;
	if (op == 2 || op == 3) {		/* DEL, MOD: drop what is there (a missing filter is no error) */
		ev(&k[0], fd, EVFILT_READ, EV_DELETE, 0); ev(&k[1], fd, EVFILT_WRITE, EV_DELETE, 0);
		kevent(epfd, &k[0], 1, 0, 0, 0); kevent(epfd, &k[1], 1, 0, 0, 0);
		if (op == 2) return 0;
	} else if (op != 1) { *__error() = EINVAL; return -1; }
	if (!e) { *__error() = EINVAL; return -1; }
	{
		int fl = EV_ADD | EV_ENABLE | ((e->events & EPOLLET) ? EV_CLEAR : 0) | ((e->events & EPOLLONESHOT) ? EV_ONESHOT : 0);
		void *u = (void *)(size_t)e->data;
		if (e->events & EPOLLIN) ev(&k[n++], fd, EVFILT_READ, fl, u);
		if (e->events & EPOLLOUT) ev(&k[n++], fd, EVFILT_WRITE, fl, u);
		if (!n) ev(&k[n++], fd, EVFILT_READ, fl, u);	/* Linux reports errors and hangups without being asked */
	}
	r = kevent(epfd, k, n, 0, 0, 0);
	return r < 0 ? -1 : 0;
}

PEAR_EXPORT int epoll_wait(int epfd, struct epoll_event *out, int max, int timeout_ms)
{
	struct kev k[64];
	struct ts t;
	int n, i;
	if (max <= 0) { *__error() = EINVAL; return -1; }
	if (max > 64) max = 64;
	t.sec = timeout_ms / 1000; t.nsec = (i64)(timeout_ms % 1000) * 1000000;
	n = kevent(epfd, 0, 0, k, max, timeout_ms < 0 ? 0 : &t);
	if (n < 0) return -1;
	for (i = 0; i < n; i++) {
		u32 e = k[i].filter == EVFILT_WRITE ? EPOLLOUT : EPOLLIN;
		if (k[i].flags & EV_EOF) e |= EPOLLHUP;
		if (k[i].flags & EV_ERROR) e |= EPOLLERR;
		out[i].events = e;
		out[i].data = (u64)(size_t)k[i].udata;
	}
	return n;
}

/* ---- eventfd ---- */
#define NFD 4096
static int wfd[NFD];

PEAR_EXPORT int eventfd(unsigned initval, int flags)
{
	int p[2];
	if (pipe(p) < 0) return -1;
	if (p[0] >= NFD) { close(p[0]); close(p[1]); *__error() = 24; return -1; }
	if (flags & 0x800) { fcntl(p[0], F_SETFL, O_NONBLOCK); fcntl(p[1], F_SETFL, O_NONBLOCK); }
	if (flags & 0x80000) { fcntl(p[0], F_SETFD, FD_CLOEXEC); fcntl(p[1], F_SETFD, FD_CLOEXEC); }
	wfd[p[0]] = p[1];
	if (initval) { u64 v = initval; write(p[1], &v, 8); }
	return p[0];
}

PEAR_EXPORT int eventfd_write(int fd, u64 value)
{
	if (fd < 0 || fd >= NFD || !wfd[fd]) { *__error() = EBADF; return -1; }
	return write(wfd[fd], &value, 8) == 8 ? 0 : -1;
}

/* ---- timerfd ---- */
struct __attribute__((packed)) itimerspec_ { struct ts interval, value; };

PEAR_EXPORT int timerfd_create(int clock, int flags)
{
	int fd = kqueue();
	(void)clock;
	if (fd >= 0 && (flags & 0x80000)) fcntl(fd, F_SETFD, FD_CLOEXEC);
	return fd;
}

PEAR_EXPORT int timerfd_settime(int fd, int flags, const struct itimerspec_ *nv, struct itimerspec_ *old)
{
	struct kev k;
	i64 ns;
	if (old) { old->interval.sec = old->interval.nsec = old->value.sec = old->value.nsec = 0; }
	if (!nv) { *__error() = EINVAL; return -1; }
	if (nv->value.sec == 0 && nv->value.nsec == 0) { ev(&k, 1, EVFILT_TIMER, EV_DELETE, 0); kevent(fd, &k, 1, 0, 0, 0); return 0; }
	ns = nv->value.sec * 1000000000L + nv->value.nsec;
	if (flags & 1) {			/* TFD_TIMER_ABSTIME */
		struct ts now;
		clock_gettime(CLOCK_UPTIME_RAW, &now);
		ns -= now.sec * 1000000000L + now.nsec;
	}
	if (ns < 1) ns = 1;
	ev(&k, 1, EVFILT_TIMER, EV_ADD | EV_ENABLE | (nv->interval.sec || nv->interval.nsec ? 0 : EV_ONESHOT), 0);
	k.fflags = NOTE_NSECONDS; k.data = ns;
	return kevent(fd, &k, 1, 0, 0, 0) < 0 ? -1 : 0;
}

PEAR_EXPORT int ppoll(void *fds, unsigned long nfds, const struct ts *t, const void *sigmask)
{
	(void)sigmask;
	return poll(fds, (unsigned)nfds, t ? (int)(t->sec * 1000 + (t->nsec + 999999) / 1000000) : -1);
}
