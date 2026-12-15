/* SPDX-License-Identifier: BSD-2-Clause: libSystem.R's epoll, eventfd and timerfd (over kqueue) as Reef's run loop uses them (Linux numbers, packed epoll_event) */
int dprintf(int, const char *, ...);
extern int epoll_create1(int), epoll_ctl(int, int, int, void *), epoll_wait(int, void *, int, int), eventfd(unsigned, int), eventfd_write(int, unsigned long), timerfd_create(int, int), timerfd_settime(int, int, const void *, void *);
extern long read(int, void *, unsigned long);
extern int *__error(void);
extern int clock_gettime(int, void *);
struct __attribute__((packed)) ee { unsigned events; unsigned long data; };
struct ts { long s, n; };
int main(void)
{
	int fail = 0;
	int ep = epoll_create1(0x80000);
	int ef = eventfd(0, 0x80800);
	int tf = timerfd_create(8, 0x80800);
	dprintf(2, "epoll=%d eventfd=%d timerfd=%d\n", ep, ef, tf);
	struct ee e = { 0x80000001u, 0x1111 };
	int r = epoll_ctl(ep, 1, ef, &e); dprintf(2, "ctl add eventfd: %d errno %d\n", r, *__error()); fail |= r;
	e.data = 0x2222;
	r = epoll_ctl(ep, 1, tf, &e); dprintf(2, "ctl add timerfd: %d errno %d\n", r, *__error()); fail |= r;
	struct ee out[4];
	r = epoll_wait(ep, out, 4, 50); dprintf(2, "wait 50 ms, nothing ready: %d\n", r); fail |= r != 0;
	eventfd_write(ef, 1);
	r = epoll_wait(ep, out, 4, 500); dprintf(2, "after eventfd_write: %d events=%x data=%lx\n", r, r > 0 ? out[0].events : 0, r > 0 ? out[0].data : 0); fail |= !(r == 1 && out[0].data == 0x1111);
	unsigned long v = 0; long n = read(ef, &v, 8); dprintf(2, "read eventfd: %ld value %lu\n", n, v); fail |= n != 8;
	struct ts now; clock_gettime(8, &now);
	struct { struct ts interval, value; } it = { { 0, 0 }, { now.s, now.n + 100000000L } };
	if (it.value.n >= 1000000000L) { it.value.s++; it.value.n -= 1000000000L; }
	r = timerfd_settime(tf, 1, &it, 0); dprintf(2, "timerfd_settime abs +100ms: %d errno %d\n", r, *__error()); fail |= r;
	r = epoll_wait(ep, out, 4, 1000); dprintf(2, "after timer: %d events=%x data=%lx\n", r, r > 0 ? out[0].events : 0, r > 0 ? out[0].data : 0); fail |= !(r == 1 && out[0].data == 0x2222);
	dprintf(2, fail ? "FAIL\n" : "ok\n");
	return fail;
}
