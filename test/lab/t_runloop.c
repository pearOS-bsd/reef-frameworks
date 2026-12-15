/* SPDX-License-Identifier: BSD-2-Clause: Reef CoreFoundation's run loop on our epoll over kqueue: a timer, a repeating timer, a run for a time, a stop from a timer */
int dprintf(int, const char *, ...);
#include <dlfcn.h>
typedef void *R;
static int fired, rep;
static R loop;
static void (*stop)(R);
static void cb(R t, void *info) { fired++; dprintf(2, "one-shot timer fired\n"); }
static void cb2(R t, void *info) { rep++; dprintf(2, "repeating timer fired #%d\n", rep); if (rep == 3) stop(loop); }
int main(void)
{
	void *h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation", RTLD_LAZY | RTLD_GLOBAL);
	if (!h) { dprintf(2, "dlopen: %s\n", dlerror()); return 3; }
	R (*cur)(void) = dlsym(h, "CFRunLoopGetCurrent");
	double (*now)(void) = dlsym(h, "CFAbsoluteTimeGetCurrent");
	R (*mk)(void *, double, double, unsigned long, long, void *, void *) = dlsym(h, "CFRunLoopTimerCreate");
	void (*add)(R, R, R) = dlsym(h, "CFRunLoopAddTimer");
	int (*run)(R, double, unsigned char) = dlsym(h, "CFRunLoopRunInMode");
	R *mode = dlsym(h, "kCFRunLoopDefaultMode");
	stop = dlsym(h, "CFRunLoopStop");
	loop = cur();
	dprintf(2, "runloop=%p\n", loop);
	add(loop, mk(0, now() + 0.2, 0, 0, 0, cb, 0), *mode);
	add(loop, mk(0, now() + 0.1, 0.1, 0, 0, cb2, 0), *mode);
	int r = run(*mode, 3.0, 0);
	dprintf(2, "run returned %d, one-shot %d, repeating %d\n", r, fired, rep);
	r = run(*mode, 0.3, 0);
	dprintf(2, "second run (nothing to do) returned %d\n", r);
	return fired == 1 && rep >= 3 ? 0 : 1;
}
