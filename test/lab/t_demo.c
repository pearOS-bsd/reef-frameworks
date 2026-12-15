/* SPDX-License-Identifier: BSD-2-Clause: a small AppKit window of Reef's frameworks: a label, a text field, a push button and a checkbox; a click on the button runs its action
 * (a class made at run time) and changes the label.  ./t_demo SECONDS */
int dprintf(int, const char *, ...);
#include <dlfcn.h>
typedef void *id; typedef struct { double x, y, w, h; } R;
static id (*gc)(const char *); static void *(*sel)(const char *); static id (*send)(id, void *, ...);
static id (*sendR)(id, void *, R);
static id (*sendRSUU)(id, void *, R, unsigned long, unsigned long, char);
static void *(*alloc_pair)(id, const char *, unsigned long); static void (*reg)(void *); static int (*add_method)(void *, void *, void *, const char *);
#define S(x) sel(x)
static id str(const char *c) { return send(gc("NSString"), S("stringWithUTF8String:"), c); }
static id label, button;
static int clicks;
static void clicked(id self, void *cmd, id sender)
{
	char b[64];
	clicks++;
	int n = 0; const char *t = "Clicked "; while (*t) b[n++] = *t++;
	b[n++] = '0' + clicks % 10; b[n++] = 0;
	send(label, S("setStringValue:"), str(b));
	dprintf(2, "button action #%d\n", clicks);
}
int main(int argc, char **argv)
{
	int secs = argc > 1 ? argv[1][0] - '0' : 8;
	void *h = dlopen("/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit", RTLD_LAZY | RTLD_GLOBAL);
	if (!h) { dprintf(2, "dlopen: %s\n", dlerror()); return 1; }
	void *oc = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
	gc = dlsym(oc, "objc_getClass"); sel = dlsym(oc, "sel_registerName"); send = dlsym(oc, "objc_msgSend"); sendR = dlsym(oc, "objc_msgSend"); sendRSUU = dlsym(oc, "objc_msgSend");
	alloc_pair = dlsym(oc, "objc_allocateClassPair"); reg = dlsym(oc, "objc_registerClassPair"); add_method = dlsym(oc, "class_addMethod");
	void *cls = alloc_pair(gc("NSObject"), "Hit", 0);
	add_method(cls, S("clicked:"), clicked, "v@:@");
	reg(cls);
	id target = send(send(gc("Hit"), S("alloc")), S("init"));
	id app = send(gc("NSApplication"), S("sharedApplication"));
	R fr = { 100, 100, 420, 240 };
	id w = sendRSUU(send(gc("NSWindow"), S("alloc")), S("initWithContentRect:styleMask:backing:defer:"), fr, 15, 2, 0);
	send(w, S("setTitle:"), str("Reef AppKit on pearOS"));
	id cv = send(w, S("contentView"));
	R lf = { 20, 190, 380, 24 };
	label = sendR(send(gc("NSTextField"), S("alloc")), S("initWithFrame:"), lf);
	send(label, S("setStringValue:"), str("Hello from Reef's AppKit on our libSystem"));
	send(label, S("setEditable:"), 0); send(label, S("setBezeled:"), 0); send(label, S("setDrawsBackground:"), 0);
	send(cv, S("addSubview:"), label);
	R tf = { 20, 140, 260, 24 };
	id field = sendR(send(gc("NSTextField"), S("alloc")), S("initWithFrame:"), tf);
	send(field, S("setStringValue:"), str(""));
	send(cv, S("addSubview:"), field);
	R bf = { 20, 90, 140, 32 };
	button = sendR(send(gc("NSButton"), S("alloc")), S("initWithFrame:"), bf);
	send(button, S("setTitle:"), str("Push me"));
	send(button, S("setBezelStyle:"), 1);
	send(button, S("setTarget:"), target); send(button, S("setAction:"), S("clicked:"));
	send(cv, S("addSubview:"), button);
	R cf = { 20, 50, 200, 24 };
	id check = sendR(send(gc("NSButton"), S("alloc")), S("initWithFrame:"), cf);
	send(check, S("setButtonType:"), 3);
	send(check, S("setTitle:"), str("A check box"));
	send(cv, S("addSubview:"), check);
	send(w, S("makeKeyAndOrderFront:"), 0);
	send(w, S("displayIfNeeded"));
	if (argc > 3 && argv[3][0] == 'z') {		/* resize the window: a bigger content area */
		typedef struct { double w, h; } SZ; void (*setsz)(id, void *, SZ) = dlsym(oc, "objc_msgSend");
		setsz(w, S("setContentSize:"), (SZ){ 560, 340 });
		dprintf(2, "resized to 560x340\n");
		send(w, S("displayIfNeeded"));
	}
	if (argc > 2 && argv[2][0] == 'r') {		/* [NSApp run]: the application's own event loop (the program is stopped from outside) */
		dprintf(2, "[NSApp run]\n");
		send(app, S("run"));
	}
	int (*run)(void *, double, unsigned char) = dlsym(RTLD_DEFAULT, "CFRunLoopRunInMode"); void **mode = dlsym(RTLD_DEFAULT, "kCFRunLoopDefaultMode");
	dprintf(2, "running for %d s\n", secs);
	run(*mode, (double)secs, 0);
	dprintf(2, "done, %d clicks\n", clicks);
	return 0;
}
