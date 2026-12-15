/* SPDX-License-Identifier: BSD-2-Clause: more of Reef's AppKit: a scroll view with a text view, a slider, a pop-up button, a progress bar, a segmented control and a main menu.
 * Shows what the host still lacks (REEF_HOST_LOG=1 prints the entries that are called and not implemented).  ./t_demo2 SECONDS */
int dprintf(int, const char *, ...);
#include <dlfcn.h>
typedef void *id; typedef struct { double x, y, w, h; } R;
static id (*gc)(const char *); static void *(*sel)(const char *); static id (*send)(id, void *, ...);
static id (*sendR)(id, void *, R);
static id (*sendRSUU)(id, void *, R, unsigned long, unsigned long, char);
#define S(x) sel(x)
static id str(const char *c) { return send(gc("NSString"), S("stringWithUTF8String:"), c); }
static id make(const char *cls, R f) { return sendR(send(gc(cls), S("alloc")), S("initWithFrame:"), f); }
int main(int argc, char **argv)
{
	int secs = argc > 1 ? argv[1][0] - '0' : 8;
	void *h = dlopen("/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit", RTLD_LAZY | RTLD_GLOBAL);
	if (!h) { dprintf(2, "dlopen: %s\n", dlerror()); return 1; }
	void *oc = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
	gc = dlsym(oc, "objc_getClass"); sel = dlsym(oc, "sel_registerName"); send = dlsym(oc, "objc_msgSend"); sendR = dlsym(oc, "objc_msgSend"); sendRSUU = dlsym(oc, "objc_msgSend");
	id app = send(gc("NSApplication"), S("sharedApplication"));
	/* main menu: Application menu with Quit */
	id bar = send(send(gc("NSMenu"), S("alloc")), S("init"));
	id appItem = send(send(gc("NSMenuItem"), S("alloc")), S("init"));
	send(bar, S("addItem:"), appItem);
	id appMenu = send(send(gc("NSMenu"), S("alloc")), S("initWithTitle:"), str("App"));
	id (*addItem)(id, void *, id, void *, id) = dlsym(oc, "objc_msgSend");
	addItem(appMenu, S("addItemWithTitle:action:keyEquivalent:"), str("Quit"), S("terminate:"), str("q"));
	send(appItem, S("setSubmenu:"), appMenu);
	send(app, S("setMainMenu:"), bar);
	R fr = { 80, 80, 560, 400 };
	id w = sendRSUU(send(gc("NSWindow"), S("alloc")), S("initWithContentRect:styleMask:backing:defer:"), fr, 15, 2, 0);
	send(w, S("setTitle:"), str("Reef AppKit: more controls"));
	id cv = send(w, S("contentView"));
	R sf = { 20, 120, 330, 250 };
	id scroll = make("NSScrollView", sf);
	send(scroll, S("setHasVerticalScroller:"), 1);
	R tf = { 0, 0, 330, 250 };
	id tv = make("NSTextView", tf);
	send(tv, S("setString:"), str("Reef's AppKit draws this NSTextView through our host: text layout from stb_truetype metrics, selection, the caret.\n\nLine three.\nLine four with a longer sentence that should wrap around the width of the text view when it is long enough.\nLine five.\nLine six.\nLine seven.\nLine eight.\nLine nine.\nLine ten."));
	send(scroll, S("setDocumentView:"), tv);
	send(cv, S("addSubview:"), scroll);
	R slf = { 370, 330, 160, 24 };
	id slider = make("NSSlider", slf);
	send(cv, S("addSubview:"), slider);
	R pf = { 370, 280, 160, 26 };
	id popup = make("NSPopUpButton", pf);
	send(popup, S("addItemWithTitle:"), str("First item")); send(popup, S("addItemWithTitle:"), str("Second item"));
	send(cv, S("addSubview:"), popup);
	R bf = { 370, 240, 160, 20 };
	id bar2 = make("NSProgressIndicator", bf);
	send(bar2, S("setIndeterminate:"), 0); send(bar2, S("setDoubleValue:"), 60.0);
	send(cv, S("addSubview:"), bar2);
	R sgf = { 370, 190, 160, 26 };
	id seg = make("NSSegmentedControl", sgf);
	send(seg, S("setSegmentCount:"), 3);
	send(cv, S("addSubview:"), seg);
	send(w, S("makeKeyAndOrderFront:"), 0);
	send(w, S("displayIfNeeded"));
	dprintf(2, "[NSApp run]\n");
	(void)secs;
	send(app, S("run"));
	return 0;
}
