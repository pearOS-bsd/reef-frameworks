/* SPDX-License-Identifier: BSD-2-Clause
 * The AppKit host of pearOS for Reef's frameworks: /usr/lib/reef-host/libreef-appkit-host.so.dylib
 *
 * Reef's AppKit, CoreGraphics, CoreText and QuartzCore reach the display, the input, the 2D drawing and the fonts through one table of
 * 317 functions that `reef_appkit_host_interface(24)` returns (docs/development/REEF-FRAMEWORKS.md section 4).  On Linux the table is
 * libreef-appkit-host.so, on a Wayland toolkit.  This is the table for pearOS: windows and input on libwsclient (our WindowServer),
 * drawing by a small software rasteriser, text by stb_truetype with a TrueType font file of the system.
 * The first version fills what one NSWindow with an NSTextField needs (windows, loop, input events, the 2D context, text) and logs the
 * first call of every other entry (REEF_HOST_LOG=1) so that the next entries are chosen by what the programs ask for.
 *
 * The contract (the callbacks structure, the path elements, the numbers of the events) is that of reef-src/src/appkit-host (BSD-3-Clause,
 * Copyright 2026 Reion Wong): see NOTICE. */
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/event.h>
#include <time.h>
#include "ws_client.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#define EXPORT __attribute__((visibility("default")))

/* ------------------------------------------------------------------ what the program gives to the host */
struct reef_ui_gc;
typedef struct reef_ui_gc reef_ui_gc;
typedef struct {
	void (*draw)(void *window, reef_ui_gc *gc, double x, double y, double width, double height);
	void (*pointer)(void *window, double x, double y, int type, int button, int clicks, unsigned modifiers);
	void (*scroll)(void *window, double deltaX, double deltaY, int precise, int stop, unsigned modifiers, int value120X, int value120Y, unsigned time);
	int (*key)(void *window, int pressed, uint32_t key, uint32_t keycode, const char *text, unsigned modifiers, int repeat);
	void (*text)(void *window, const char *commit, const char *preedit, int cursor);
	void (*window)(void *window, int event, double first, double second);
	void (*menuItem)(void *item);
	void (*menuOpens)(void *menu);
	unsigned (*drag)(void *window, int event, double x, double y, void *offer, unsigned actions, unsigned modifiers);
	void (*statusItem)(void *item, int action, double x, double y);
	void (*terminate)(void);
	void (*screensChanged)(void);
	void (*drawRects)(void *window, reef_ui_gc *gc, const double *rects, unsigned count);
	void (*launched)(int count, const char *const *items, const char *token);
	void (*quit)(void);
	void (*themeChanged)(void);
	void (*languageChanged)(void);
	void (*drawPlane)(void *window, void *plane, reef_ui_gc *gc, const double *rects, unsigned count);
	void (*frame)(void *window);
	void (*dockMenu)(void);
	void (*gesture)(void *window, int type, unsigned fingers, double x, double y, double scale, double rotation, int cancelled, unsigned modifiers, unsigned time);
} callbacks_t;
static callbacks_t cb;

typedef struct { int type; double p[6]; } path_el;		/* 0 move, 1 line, 2 quadratic, 3 cubic, 4 close */

static int logging;
static void say(const char *fmt, ...)
{
	va_list ap; char b[512]; int n;
	va_start(ap, fmt); n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
	write(2, b, (size_t)n);
}

/* ------------------------------------------------------------------ the table: stubs that log, implementations that replace them */
static const char *const names[317] = {
#define N(i, n) #n,
#include "names.inc"
#undef N
};
static int calls[317];
EXPORT void reef_host_note_call(int i) { if (logging && calls[i]++ < 1) say("[host] unimplemented #%d %s\n", i, names[i]); }

/* one tiny stub per entry: keeps the argument registers, logs the index, returns 0 in rax and xmm0 (a double result is 0 too) */
#define STUB(i) __asm__(".text\n.p2align 4\n_reef_hs" #i ":\n\tpushq %rbp\n\tmovq %rsp,%rbp\n\tpushq %rdi\n\tpushq %rsi\n\tpushq %rdx\n\tpushq %rcx\n\tpushq %r8\n\tpushq %r9\n\tmovl $" #i ",%edi\n\tcallq _reef_host_note_call\n\tpopq %r9\n\tpopq %r8\n\tpopq %rcx\n\tpopq %rdx\n\tpopq %rsi\n\tpopq %rdi\n\txorl %eax,%eax\n\tpxor %xmm0,%xmm0\n\tpopq %rbp\n\tretq\n");
#define N(i, n) STUB(i)
#include "names.inc"
#undef N
#define N(i, n) extern char reef_hs##i[] __asm__("_reef_hs" #i);
#include "names.inc"
#undef N

static void *table[318];
static void *const stubs[317] = {
#define N(i, n) reef_hs##i,
#include "names.inc"
#undef N
};
static void put(const char *name, void *fn)
{
	int i;
	for (i = 0; i < 317; i++) if (!strcmp(names[i], name)) { table[1 + i] = fn; return; }
	say("[host] no such entry: %s\n", name);
}

/* ------------------------------------------------------------------ gc, text (declared here, defined below) */
typedef struct reef_ui_text reef_ui_text;

/* ------------------------------------------------------------------ windows and the loop */
typedef struct hwin {
	void *ctx;
	ws_win w;
	ws_surface *px;			/* what is drawn into: the window's own backing store, or after a resize a shared buffer bound to the window */
	ws_cbuf cbuf; int has_cbuf; uint32_t sid;
	int pw, ph;			/* pixels = points: scale 1 */
	int shown, dirty, active, flags;
	double minw, minh, maxw, maxh;
	char title[128];
	struct hwin *next;
} hwin;
static hwin *windows;
static ws_conn *conn;
static int kq = -1, wake[2] = { -1, -1 };
static int screen_w = 1280, screen_h = 800;
static int started;

static int connect_ws(void)
{
	if (conn) return 0;
	conn = ws_connect(NULL);
	if (!conn) { say("reef host: no window server (WS_SOCKET=%s)\n", getenv("WS_SOCKET") ? getenv("WS_SOCKET") : "(unset)"); return -1; }
	ws_conn_screen(conn, &screen_w, &screen_h);
	return 0;
}

static int host_initialize(int argc, const char *const *argv, const char *identifier, const callbacks_t *given)
{
	(void)argc; (void)argv; (void)identifier;
	if (started) return 0;
	started = 1;
	logging = getenv("REEF_HOST_LOG") != NULL;
	cb = *given;
	return connect_ws() ? -1 : 0;
}

static int host_loop_descriptor(void)
{
	if (kq >= 0) return kq;
	if (connect_ws()) return -1;
	kq = kqueue();
	pipe(wake);
	fcntl(wake[0], F_SETFL, O_NONBLOCK); fcntl(wake[1], F_SETFL, O_NONBLOCK);
	struct kevent k[2];
	EV_SET(&k[0], (uintptr_t)ws_conn_event_fd(conn), EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, 0);
	EV_SET(&k[1], (uintptr_t)wake[0], EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, 0);
	kevent(kq, k, 2, 0, 0, 0);
	return kq;
}

static void poke(void) { char c = 1; if (wake[1] >= 0) write(wake[1], &c, 1); }

static hwin *by_id(ws_wid id)
{
	hwin *h;
	for (h = windows; h; h = h->next) if (h->w.id == id) return h;
	return 0;
}

static void paint(hwin *h);

/* the keys: the window server delivers the Mac's virtual key codes and CGEventFlags; Reef's AppKit wants an xkb keysym, the evdev code,
 * the text, and the toolkit's modifier bits (1 shift, 2 control, 4 alt, 8 super) */
static unsigned mods_of(uint32_t flags)
{
	return ((flags & 0x20000) ? 1u : 0) | ((flags & 0x40000) ? 2u : 0) | ((flags & 0x80000) ? 4u : 0) | ((flags & 0x100000) ? 8u : 0);
}
static const struct { int vk; unsigned char lower, upper; unsigned evdev; } ansi[] = {
	{ 0, 'a', 'A', 30 }, { 1, 's', 'S', 31 }, { 2, 'd', 'D', 32 }, { 3, 'f', 'F', 33 }, { 4, 'h', 'H', 35 }, { 5, 'g', 'G', 34 }, { 6, 'z', 'Z', 44 },
	{ 7, 'x', 'X', 45 }, { 8, 'c', 'C', 46 }, { 9, 'v', 'V', 47 }, { 11, 'b', 'B', 48 }, { 12, 'q', 'Q', 16 }, { 13, 'w', 'W', 17 }, { 14, 'e', 'E', 18 },
	{ 15, 'r', 'R', 19 }, { 16, 'y', 'Y', 21 }, { 17, 't', 'T', 20 }, { 18, '1', '!', 2 }, { 19, '2', '@', 3 }, { 20, '3', '#', 4 }, { 21, '4', '$', 5 },
	{ 22, '6', '^', 7 }, { 23, '5', '%', 6 }, { 24, '=', '+', 13 }, { 25, '9', '(', 10 }, { 26, '7', '&', 8 }, { 27, '-', '_', 12 }, { 28, '8', '*', 9 },
	{ 29, '0', ')', 11 }, { 30, ']', '}', 27 }, { 31, 'o', 'O', 24 }, { 32, 'u', 'U', 22 }, { 33, '[', '{', 26 }, { 34, 'i', 'I', 23 }, { 35, 'p', 'P', 25 },
	{ 37, 'l', 'L', 38 }, { 38, 'j', 'J', 36 }, { 39, '\'', '"', 40 }, { 40, 'k', 'K', 37 }, { 41, ';', ':', 39 }, { 42, '\\', '|', 43 }, { 43, ',', '<', 51 },
	{ 44, '/', '?', 53 }, { 45, 'n', 'N', 49 }, { 46, 'm', 'M', 50 }, { 47, '.', '>', 52 }, { 49, ' ', ' ', 57 }, { 50, '`', '~', 41 }, { -1, 0, 0, 0 }
};
static const struct { int vk; uint32_t keysym; unsigned evdev; } special[] = {
	{ 36, 0xff0d, 28 }, { 48, 0xff09, 15 }, { 51, 0xff08, 14 }, { 53, 0xff1b, 1 }, { 117, 0xffff, 111 }, { 115, 0xff50, 102 }, { 119, 0xff57, 107 },
	{ 116, 0xff55, 104 }, { 121, 0xff56, 109 }, { 123, 0xff51, 105 }, { 124, 0xff53, 106 }, { 125, 0xff54, 108 }, { 126, 0xff52, 103 }, { 76, 0xff8d, 96 }, { -1, 0, 0 }
};
static unsigned key_translate(int vk, uint32_t flags, uint32_t *keysym, uint32_t *evdev, char *text)
{
	unsigned mods = mods_of(flags);
	int i;
	text[0] = 0;
	for (i = 0; ansi[i].vk >= 0; i++)
		if (ansi[i].vk == vk) {
			unsigned char c = (mods & 1) ? ansi[i].upper : ansi[i].lower;
			*keysym = c; *evdev = ansi[i].evdev;
			if (!(mods & (2 | 8))) { text[0] = (char)c; text[1] = 0; }
			return mods;
		}
	for (i = 0; special[i].vk >= 0; i++)
		if (special[i].vk == vk) {
			*keysym = special[i].keysym; *evdev = special[i].evdev;
			if (vk == 36) { text[0] = '\r'; text[1] = 0; } else if (vk == 48) { text[0] = '\t'; text[1] = 0; }
			return mods;
		}
	*keysym = 0; *evdev = 0;
	return mods;
}
static int last_button, clicks = 1;
static double click_time, click_x, click_y;

static void dispatch_event(const ws_event *e)
{
	hwin *h = by_id(e->wid);
	if (!h) return;
	switch (e->type) {
	case WS_EV_MOUSE_DOWN: case WS_EV_MOUSE_UP: case WS_EV_MOUSE_MOVE: case WS_EV_TRACK_ENTER: case WS_EV_TRACK_EXIT: {
		int t = e->type == WS_EV_MOUSE_DOWN ? 0 : e->type == WS_EV_MOUSE_UP ? 1 : e->type == WS_EV_MOUSE_MOVE ? 2 : e->type == WS_EV_TRACK_ENTER ? 3 : 4;
		int button = (e->buttons & 1) ? 0 : (e->buttons & 2) ? 1 : (e->buttons & 4) ? 2 : last_button;
		unsigned mods = mods_of(e->flags);
		if (t == 0) {
			struct timespec ts; double now;
			clock_gettime(CLOCK_MONOTONIC, &ts); now = ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
			if (now - click_time < 400 && fabs(e->x - click_x) < 5 && fabs(e->y - click_y) < 5 && button == last_button) clicks++; else clicks = 1;
			click_time = now; click_x = e->x; click_y = e->y; last_button = button;
		}
		if (logging && t < 3) say("[host] pointer %s %d,%d button %d clicks %d buttons %x\n", t == 0 ? "down" : t == 1 ? "up" : "move", e->x, e->y, button, clicks, e->buttons);
		if (cb.pointer) cb.pointer(h->ctx, e->x, e->y, t, button, clicks, mods);
		break; }
	case WS_EV_SCROLL:
		if (cb.scroll) cb.scroll(h->ctx, e->dx, e->dy, e->continuous, 0, 0, e->dx * 120, e->dy * 120, 0);
		break;
	case WS_EV_FOCUS_IN: case WS_EV_FOCUS_OUT:
		h->active = e->type == WS_EV_FOCUS_IN;
		if (cb.window) { cb.window(h->ctx, 2, h->active, 0); cb.window(h->ctx, 5, h->active, 0); }
		break;
	case WS_EV_KEY_DOWN: case WS_EV_KEY_UP: {
		uint32_t keysym = 0, evdev = 0;
		char text[8] = "";
		unsigned mods = key_translate(e->key, e->flags, &keysym, &evdev, text);
		if (logging) say("[host] key vk %d %s -> keysym %x text '%s' mods %u\n", e->key, e->type == WS_EV_KEY_DOWN ? "down" : "up", keysym, text, mods);
		if (keysym && cb.key) {
			int r = cb.key(h->ctx, e->type == WS_EV_KEY_DOWN, keysym, evdev, text, mods, 0);
			if (logging) say("[host] key callback returned %d\n", r);
			if (e->type == WS_EV_KEY_DOWN && text[0] && !(mods & (2 | 8)) && cb.text) cb.text(h->ctx, text, "", 0);
		}
		break; }
	default: break;
	}
}

static void host_loop_dispatch(void)
{
	ws_event e;
	hwin *h;
	char junk[64];
	while (read(wake[0], junk, sizeof junk) > 0) ;
	while (ws_conn_next_pushed_event(conn, 0, &e)) dispatch_event(&e);
	for (h = windows; h; h = h->next) if (h->shown && h->dirty) paint(h);
}

static void *host_window_create(void *context, double width, double height, int flags, hwin *parent, double x, double y)
{
	hwin *h;
	(void)parent;
	if (flags & 8) return 0;				/* status items: not supported (hostStatusItemsSupported answers 0) */
	if (connect_ws()) return 0;
	h = calloc(1, sizeof *h);
	h->ctx = context; h->flags = flags;
	h->pw = (int)(width + 0.5); h->ph = (int)(height + 0.5);
	if (h->pw < 1) h->pw = 1;
	if (h->ph < 1) h->ph = 1;
	if (ws_win_create(conn, (ws_rect){ (flags & 1) ? (int)x : (screen_w - h->pw) / 2, (flags & 1) ? (int)y : (screen_h - h->ph) / 3, h->pw, h->ph }, 0, &h->w)) { free(h); return 0; }
	h->px = h->w.px;
	memset(h->px->px, 0, h->px->stride * (size_t)h->px->h);
	h->next = windows; windows = h;
	if (logging) say("[host] window %u %dx%d flags %d\n", h->w.id, h->pw, h->ph, flags);
	return h;
}

static void host_window_destroy(hwin *h)
{
	hwin **p;
	for (p = &windows; *p; p = &(*p)->next) if (*p == h) { *p = h->next; break; }
	ws_win_release(conn, &h->w);
	free(h);
}

static void host_window_show(hwin *h)
{
	if (!h->shown) {
		h->shown = 1;
		ws_win_order(conn, &h->w, 1, 0);
		if (!(h->flags & 2)) ws_win_shadow(conn, &h->w, 12, 1);
		if (cb.window) { cb.window(h->ctx, 0, h->pw, h->ph); cb.window(h->ctx, 2, 1, 0); cb.window(h->ctx, 5, 1, 0); }
	}
	h->dirty = 1; poke();
}
static void host_window_request_paint(hwin *h) { h->dirty = 1; poke(); }
static void host_window_size(hwin *h, double *w, double *hh) { *w = h->pw; *hh = h->ph; }
static double host_window_scale(hwin *h) { (void)h; return 1.0; }
static int host_window_is_active(hwin *h) { return h->active; }
static void host_window_activate(hwin *h) { ws_win_set_key(conn, &h->w); h->active = 1; if (cb.window) cb.window(h->ctx, 2, 1, 0); }
static void host_window_set_title(hwin *h, const char *t) { snprintf(h->title, sizeof h->title, "%s", t ? t : ""); }
static void host_window_resize(hwin *h, double w, double hh)
{
	/* the window server keeps the backing store of the size of its creation: a new size is a new shared buffer (the IOSurface exchange of the window server)
	 * bound to the window's surface, then the frame changes */
	int nw = (int)(w + 0.5), nh = (int)(hh + 0.5);
	ws_cbuf nb;
	ws_rect r = { 0, 0, 0, 0 };
	if (nw < 1) nw = 1;
	if (nh < 1) nh = 1;
	if (nw == h->pw && nh == h->ph) return;
	if (ws_cbuf_create(conn, nw, nh, &nb)) { if (logging) say("[host] resize: no shared buffer %dx%d\n", nw, nh); return; }
	if (!h->has_cbuf && ws_surface_add(conn, &h->w, &h->sid)) { ws_cbuf_release(conn, &nb); return; }
	if (ws_surface_bind_buffer(conn, &h->w, h->sid, &nb)) { if (logging) say("[host] resize: cannot bind\n"); ws_cbuf_release(conn, &nb); return; }
	ws_win_get_bounds(conn, &h->w, &r);
	r.w = nw; r.h = nh;
	ws_win_set_frame(conn, &h->w, r);
	if (h->has_cbuf) ws_cbuf_release(conn, &h->cbuf);
	h->cbuf = nb; h->has_cbuf = 1; h->px = nb.buf.cpu;
	memset(h->px->px, 0, h->px->stride * (size_t)h->px->h);
	h->pw = nw; h->ph = nh;
	if (cb.window) cb.window(h->ctx, 0, nw, nh);
	h->dirty = 1; poke();
	if (logging) say("[host] window %u resized to %dx%d\n", h->w.id, nw, nh);
}
static void host_window_nop(void) {}
static void host_window_ignore_size(hwin *h, double w, double hh) { (void)h; (void)w; (void)hh; }
static void host_main_screen_size(double *w, double *h) { connect_ws(); *w = screen_w; *h = screen_h; }
static double host_main_scale(void) { return 1.0; }
static const char *system_font_family(void) { return "Inter"; }
static int host_is_headless(void) { return 0; }
static int host_is_dark(void) { return 0; }
static uint32_t host_highlight_color(void) { return 0xff0a60ff; }
static uint32_t host_text_color(void) { return 0xff000000; }
static int host_screen_count(void) { return 1; }
static void host_screen_geometry(unsigned i, double *r) { (void)i; connect_ws(); r[0] = 0; r[1] = 0; r[2] = screen_w; r[3] = screen_h; }
static void host_window_set_position(hwin *h, double x, double y) { ws_win_move(conn, &h->w, (int)x, (int)y); }
static void host_window_position(hwin *h, double *x, double *y)
{
	ws_rect r = { 0, 0, 0, 0 };
	ws_win_get_bounds(conn, &h->w, &r);
	*x = r.x; *y = r.y;
}
static int host_status_items_supported(void) { return 0; }
static void host_window_hide(hwin *h) { ws_win_order(conn, &h->w, 0, 0); h->shown = 0; }
static int host_window_is_transparent(hwin *h) { return (h->flags & 2) != 0; }
static void host_window_request_paint_rect(hwin *h, double x, double y, double w, double hh) { (void)x; (void)y; (void)w; (void)hh; h->dirty = 1; poke(); }
static void host_window_set_opacity(hwin *h, double a) { ws_win_alpha(conn, &h->w, (float)a); }
static void host_window_set_context(hwin *h, void *ctx) { h->ctx = ctx; }
static long host_thread_id(void) { return (long)getpid(); }
static int host_window_save_png(hwin *h, const char *path)
{
	(void)h; (void)path;		/* wsshot of the window server does the screenshots here */
	return 0;
}
/* Reef's cursor numbers (1 pointer, 2 text, 3 move, 4 grab, 5 grabbing, 6 not allowed, 7 and 8 resize, 10 crosshair ...) to the window server's standard shapes
 * (0 arrow, 1 I-beam, 2 pointing hand, 3 crosshair, 4 left-right, 5 up-down, 8 open hand, 9 closed hand, 10 move) */
static void host_window_set_cursor(hwin *h, int cursor)
{
	static const signed char shape[] = { 0, 2, 1, 10, 8, 9, 0, 4, 5, 0, 3 };
	(void)h;
	ws_cursor_set_shape(conn, cursor >= 0 && cursor < (int)sizeof shape ? shape[cursor] : 0);
}

/* ------------------------------------------------------------------ the 2D context: a software rasteriser on premultiplied BGRA (RGBA when asked) */
typedef struct {
	double m[6];				/* a b c d tx ty: x' = a x + c y + tx, y' = b x + d y + ty */
	double fill[4], stroke[4];		/* red green blue alpha, not premultiplied */
	double alpha, lw, miter;
	int cap, join, composite;
	double clip[4];			/* device rectangle x0 y0 x1 y1 */
} gcstate;
struct reef_ui_gc {
	uint8_t *px;
	int w, h, rgba;
	size_t stride;
	gcstate s;
	gcstate stack[64];
	int sp;
};

static void mat_apply(const double *m, double x, double y, double *ox, double *oy) { *ox = m[0] * x + m[2] * y + m[4]; *oy = m[1] * x + m[3] * y + m[5]; }
static double mat_scale(const double *m) { double d = fabs(m[0] * m[3] - m[1] * m[2]); return d > 0 ? sqrt(d) : 1; }

static void gc_reset(reef_ui_gc *g)
{
	gcstate *s = &g->s;
	memset(s, 0, sizeof *s);
	s->m[0] = s->m[3] = 1;
	s->fill[3] = s->stroke[3] = 1; s->alpha = 1; s->lw = 1; s->miter = 10;
	s->clip[0] = 0; s->clip[1] = 0; s->clip[2] = g->w; s->clip[3] = g->h;
	g->sp = 0;
}

static inline void put_px(reef_ui_gc *g, int x, int y, double r, double gr, double b, double a)	/* a: coverage times alpha; colour not premultiplied */
{
	uint8_t *p = g->px + (size_t)y * g->stride + (size_t)x * 4;
	double inv = 1 - a;
	double pr = r * a, pg = gr * a, pb = b * a;
	if (g->rgba) {
		p[0] = (uint8_t)(pr * 255 + p[0] * inv + 0.5); p[1] = (uint8_t)(pg * 255 + p[1] * inv + 0.5); p[2] = (uint8_t)(pb * 255 + p[2] * inv + 0.5);
	} else {
		p[2] = (uint8_t)(pr * 255 + p[2] * inv + 0.5); p[1] = (uint8_t)(pg * 255 + p[1] * inv + 0.5); p[0] = (uint8_t)(pb * 255 + p[0] * inv + 0.5);
	}
	p[3] = (uint8_t)(a * 255 + p[3] * inv + 0.5);
}

typedef struct { double x0, y0, x1, y1; int dir; } edge;
typedef struct { edge *e; int n, cap; } edges;
static void add_edge(edges *E, double x0, double y0, double x1, double y1)
{
	if (y0 == y1) return;
	if (E->n == E->cap) { E->cap = E->cap ? E->cap * 2 : 256; E->e = realloc(E->e, (size_t)E->cap * sizeof(edge)); }
	if (y0 < y1) E->e[E->n++] = (edge){ x0, y0, x1, y1, 1 };
	else E->e[E->n++] = (edge){ x1, y1, x0, y0, -1 };
}

static int cmp_d(const void *a, const void *b) { double x = ((const double *)a)[0], y = ((const double *)b)[0]; return x < y ? -1 : x > y; }

/* scan convert with 5 sub scanlines per row and exact horizontal coverage; paint(x, y, coverage) per pixel */
typedef void (*painter)(reef_ui_gc *, int x, int y, double cov, void *arg);
static void scan(reef_ui_gc *g, edges *E, int evenodd, painter pt, void *arg)
{
	enum { S = 5 };
	double miny = 1e30, maxy = -1e30, *cov;
	int y, i, s, x0 = (int)floor(g->s.clip[0]), x1 = (int)ceil(g->s.clip[2]), n;
	double (*xs)[2];
	if (!E->n || x1 <= x0) return;
	for (i = 0; i < E->n; i++) { if (E->e[i].y0 < miny) miny = E->e[i].y0; if (E->e[i].y1 > maxy) maxy = E->e[i].y1; }
	{
		int ya = (int)floor(fmax(miny, g->s.clip[1])), yb = (int)ceil(fmin(maxy, g->s.clip[3]));
		cov = malloc((size_t)(x1 - x0 + 2) * sizeof(double));
		xs = malloc((size_t)(E->n + 1) * sizeof *xs);
		for (y = ya; y < yb; y++) {
			memset(cov, 0, (size_t)(x1 - x0 + 2) * sizeof(double));
			int any = 0;
			for (s = 0; s < S; s++) {
				double sy = y + (s + 0.5) / S;
				n = 0;
				for (i = 0; i < E->n; i++) {
					edge *e = &E->e[i];
					if (sy < e->y0 || sy >= e->y1) continue;
					xs[n][0] = e->x0 + (sy - e->y0) * (e->x1 - e->x0) / (e->y1 - e->y0);
					xs[n][1] = e->dir; n++;
				}
				if (n < 2) continue;
				qsort(xs, (size_t)n, sizeof *xs, cmp_d);
				int wind = 0;
				for (i = 0; i + 1 < n; i++) {
					wind += (int)xs[i][1];
					if (evenodd ? (i & 1) == 0 : wind != 0) {
						double a = xs[i][0], b = xs[i + 1][0];
						if (a < x0) a = x0;
						if (b > x1) b = x1;
						if (b <= a) continue;
						int ia = (int)floor(a), ib = (int)floor(b);
						if (ia == ib) cov[ia - x0] += (b - a) / S;
						else {
							cov[ia - x0] += (ia + 1 - a) / S;
							for (int k = ia + 1; k < ib; k++) cov[k - x0] += 1.0 / S;
							if (ib < x1) cov[ib - x0] += (b - ib) / S;
						}
						any = 1;
					}
				}
			}
			if (any) for (i = x0; i < x1; i++) if (cov[i - x0] > 0.002) pt(g, i, y, cov[i - x0] > 1 ? 1 : cov[i - x0], arg);
		}
		free(cov); free(xs);
	}
}

static void paint_solid(reef_ui_gc *g, int x, int y, double cov, void *arg)
{
	const double *c = arg;
	if (x < 0 || y < 0 || x >= g->w || y >= g->h || x < g->s.clip[0] || x >= g->s.clip[2] || y < g->s.clip[1] || y >= g->s.clip[3]) return;
	put_px(g, x, y, c[0], c[1], c[2], c[3] * g->s.alpha * cov);
}

/* path -> polylines in device space; contour boundaries in `starts` */
typedef struct { double *p; int n, cap; int *starts; int ns, scap; } poly;
static void poly_pt(poly *P, double x, double y)
{
	if (P->n == P->cap) { P->cap = P->cap ? P->cap * 2 : 256; P->p = realloc(P->p, (size_t)P->cap * 2 * sizeof(double)); }
	P->p[2 * P->n] = x; P->p[2 * P->n + 1] = y; P->n++;
}
static void poly_start(poly *P)
{
	if (P->ns == P->scap) { P->scap = P->scap ? P->scap * 2 : 16; P->starts = realloc(P->starts, (size_t)P->scap * sizeof(int)); }
	P->starts[P->ns++] = P->n;
}
static void flatten(reef_ui_gc *g, const path_el *el, unsigned count, poly *P, int *closed_flags)
{
	double cx = 0, cy = 0, sx = 0, sy = 0, x, y;
	unsigned i;
	int open = 0;
	(void)closed_flags;
	for (i = 0; i < count; i++) {
		const double *p = el[i].p;
		switch (el[i].type) {
		case 0: poly_start(P); mat_apply(g->s.m, p[0], p[1], &x, &y); poly_pt(P, x, y); cx = p[0]; cy = p[1]; sx = cx; sy = cy; open = 1; break;
		case 1: if (!open) { poly_start(P); mat_apply(g->s.m, cx, cy, &x, &y); poly_pt(P, x, y); open = 1; }
			mat_apply(g->s.m, p[0], p[1], &x, &y); poly_pt(P, x, y); cx = p[0]; cy = p[1]; break;
		case 2: case 3: {
			int k, steps = 14;
			double x0 = cx, y0 = cy, q[6];
			if (!open) { poly_start(P); mat_apply(g->s.m, cx, cy, &x, &y); poly_pt(P, x, y); open = 1; }
			if (el[i].type == 2) {	/* quadratic as cubic */
				q[0] = x0 + 2.0 / 3 * (p[0] - x0); q[1] = y0 + 2.0 / 3 * (p[1] - y0); q[2] = p[2] + 2.0 / 3 * (p[0] - p[2]); q[3] = p[3] + 2.0 / 3 * (p[1] - p[3]); q[4] = p[2]; q[5] = p[3];
			} else memcpy(q, p, sizeof q);
			for (k = 1; k <= steps; k++) {
				double t = (double)k / steps, u = 1 - t;
				double bx = u * u * u * x0 + 3 * u * u * t * q[0] + 3 * u * t * t * q[2] + t * t * t * q[4];
				double by = u * u * u * y0 + 3 * u * u * t * q[1] + 3 * u * t * t * q[3] + t * t * t * q[5];
				mat_apply(g->s.m, bx, by, &x, &y); poly_pt(P, x, y);
			}
			cx = q[4]; cy = q[5]; break; }
		case 4: if (open) { mat_apply(g->s.m, sx, sy, &x, &y); poly_pt(P, x, y); cx = sx; cy = sy; open = 0; } break;
		}
	}
}
static void poly_free(poly *P) { free(P->p); free(P->starts); memset(P, 0, sizeof *P); }

static void edges_of_poly(poly *P, edges *E)
{
	int c, i;
	for (c = 0; c < P->ns; c++) {
		int a = P->starts[c], b = c + 1 < P->ns ? P->starts[c + 1] : P->n;
		for (i = a; i < b; i++) {
			int j = i + 1 < b ? i + 1 : a;
			add_edge(E, P->p[2 * i], P->p[2 * i + 1], P->p[2 * j], P->p[2 * j + 1]);
		}
	}
}

static void fill_path(reef_ui_gc *g, const path_el *el, unsigned count, int evenodd, const double *color)
{
	poly P = { 0 }; edges E = { 0 };
	flatten(g, el, count, &P, 0);
	edges_of_poly(&P, &E);
	scan(g, &E, evenodd, paint_solid, (void *)color);
	free(E.e); poly_free(&P);
}

static void add_poly4(edges *E, const double *q)	/* a convex quad, made counter clockwise */
{
	double area = 0; int i;
	for (i = 0; i < 4; i++) { int j = (i + 1) & 3; area += q[2 * i] * q[2 * j + 1] - q[2 * j] * q[2 * i + 1]; }
	for (i = 0; i < 4; i++) {
		int j = (i + 1) & 3, a = area >= 0 ? i : 3 - i, b = area >= 0 ? j : (3 - j);
		add_edge(E, q[2 * a], q[2 * a + 1], q[2 * b], q[2 * b + 1]);
	}
}
static void add_circle(edges *E, double cx, double cy, double r)
{
	int i, n = r < 3 ? 10 : 20;
	for (i = 0; i < n; i++) {
		double a0 = 6.283185307179586 * i / n, a1 = 6.283185307179586 * (i + 1) / n;
		add_edge(E, cx + r * cos(a0), cy + r * sin(a0), cx + r * cos(a1), cy + r * sin(a1));
	}
}
static void stroke_poly(reef_ui_gc *g, poly *P, int closed_all, const double *color)
{
	edges E = { 0 };
	double hw = g->s.lw * mat_scale(g->s.m) / 2;
	int c, i;
	if (hw < 0.35) hw = 0.35;
	for (c = 0; c < P->ns; c++) {
		int a = P->starts[c], b = c + 1 < P->ns ? P->starts[c + 1] : P->n;
		for (i = a; i + 1 < b; i++) {
			double x0 = P->p[2 * i], y0 = P->p[2 * i + 1], x1 = P->p[2 * i + 2], y1 = P->p[2 * i + 3];
			double dx = x1 - x0, dy = y1 - y0, l = sqrt(dx * dx + dy * dy), nx, ny, q[8];
			if (l < 1e-9) continue;
			nx = -dy / l * hw; ny = dx / l * hw;
			if (g->s.cap == 2 && i == a) { x0 -= dx / l * hw; y0 -= dy / l * hw; }
			if (g->s.cap == 2 && i + 2 == b) { x1 += dx / l * hw; y1 += dy / l * hw; }
			q[0] = x0 + nx; q[1] = y0 + ny; q[2] = x1 + nx; q[3] = y1 + ny; q[4] = x1 - nx; q[5] = y1 - ny; q[6] = x0 - nx; q[7] = y0 - ny;
			add_poly4(&E, q);
			if (i > a && hw > 0.8) add_circle(&E, P->p[2 * i], P->p[2 * i + 1], hw);	/* joins: round */
		}
		if (g->s.cap == 1 && b - a >= 2 && hw > 0.8) {
			add_circle(&E, P->p[2 * a], P->p[2 * a + 1], hw);
			add_circle(&E, P->p[2 * (b - 1)], P->p[2 * (b - 1) + 1], hw);
		}
	}
	(void)closed_all;
	scan(g, &E, 0, paint_solid, (void *)color);
	free(E.e);
}

static void rect_path(double x, double y, double w, double h, path_el *el)
{
	el[0] = (path_el){ 0, { x, y } }; el[1] = (path_el){ 1, { x + w, y } }; el[2] = (path_el){ 1, { x + w, y + h } }; el[3] = (path_el){ 1, { x, y + h } }; el[4] = (path_el){ 4, { 0 } };
}

static void gc_save(reef_ui_gc *g) { if (g->sp < 64) g->stack[g->sp++] = g->s; }
static void gc_restore(reef_ui_gc *g) { if (g->sp > 0) g->s = g->stack[--g->sp]; }
static void gc_concat(reef_ui_gc *g, const double *n)	/* new transform applied first: M' = N x M */
{
	double *m = g->s.m, r[6];
	r[0] = n[0] * m[0] + n[1] * m[2]; r[1] = n[0] * m[1] + n[1] * m[3];
	r[2] = n[2] * m[0] + n[3] * m[2]; r[3] = n[2] * m[1] + n[3] * m[3];
	r[4] = n[4] * m[0] + n[5] * m[2] + m[4]; r[5] = n[4] * m[1] + n[5] * m[3] + m[5];
	memcpy(m, r, sizeof r);
}
static void gc_set_transform(reef_ui_gc *g, const double *n) { memcpy(g->s.m, n, 6 * sizeof(double)); }
static void gc_transform(reef_ui_gc *g, double *n) { memcpy(n, g->s.m, 6 * sizeof(double)); }
static double gc_device_scale(reef_ui_gc *g) { (void)g; return 1.0; }
static void clip_to_device(reef_ui_gc *g, double x0, double y0, double x1, double y1)
{
	if (x0 > g->s.clip[0]) g->s.clip[0] = x0;
	if (y0 > g->s.clip[1]) g->s.clip[1] = y0;
	if (x1 < g->s.clip[2]) g->s.clip[2] = x1;
	if (y1 < g->s.clip[3]) g->s.clip[3] = y1;
	if (g->s.clip[2] < g->s.clip[0]) g->s.clip[2] = g->s.clip[0];
	if (g->s.clip[3] < g->s.clip[1]) g->s.clip[3] = g->s.clip[1];
}
static void gc_clip_to_rect(reef_ui_gc *g, double x, double y, double w, double h)
{
	double ax, ay, bx, by, cx, cy, dx, dy;
	mat_apply(g->s.m, x, y, &ax, &ay); mat_apply(g->s.m, x + w, y, &bx, &by); mat_apply(g->s.m, x + w, y + h, &cx, &cy); mat_apply(g->s.m, x, y + h, &dx, &dy);
	clip_to_device(g, fmin(fmin(ax, bx), fmin(cx, dx)), fmin(fmin(ay, by), fmin(cy, dy)), fmax(fmax(ax, bx), fmax(cx, dx)), fmax(fmax(ay, by), fmax(cy, dy)));
}
static void gc_clip_to_path(reef_ui_gc *g, const path_el *el, unsigned count, int evenodd)	/* approximated by the bounds of the path */
{
	poly P = { 0 }; int i;
	double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
	(void)evenodd;
	flatten(g, el, count, &P, 0);
	for (i = 0; i < P.n; i++) { x0 = fmin(x0, P.p[2 * i]); x1 = fmax(x1, P.p[2 * i]); y0 = fmin(y0, P.p[2 * i + 1]); y1 = fmax(y1, P.p[2 * i + 1]); }
	if (P.n) clip_to_device(g, x0, y0, x1, y1);
	poly_free(&P);
}
static void gc_reset_clip(reef_ui_gc *g) { g->s.clip[0] = 0; g->s.clip[1] = 0; g->s.clip[2] = g->w; g->s.clip[3] = g->h; }
static void gc_clip_bounds(reef_ui_gc *g, double *r)
{
	/* the clip in user space (the transform is a scale and a translation in practice) */
	double s = mat_scale(g->s.m);
	r[0] = (g->s.clip[0] - g->s.m[4]) / s; r[1] = (g->s.clip[1] - g->s.m[5]) / s;
	r[2] = (g->s.clip[2] - g->s.clip[0]) / s; r[3] = (g->s.clip[3] - g->s.clip[1]) / s;
}
static void gc_set_alpha(reef_ui_gc *g, double a) { g->s.alpha = a; }
static void gc_set_composite(reef_ui_gc *g, int c) { g->s.composite = c; }
static void gc_nop_int(reef_ui_gc *g, int v) { (void)g; (void)v; }
static void gc_set_fill(reef_ui_gc *g, double r, double gr, double b, double a) { g->s.fill[0] = r; g->s.fill[1] = gr; g->s.fill[2] = b; g->s.fill[3] = a; }
static void gc_set_stroke(reef_ui_gc *g, double r, double gr, double b, double a) { g->s.stroke[0] = r; g->s.stroke[1] = gr; g->s.stroke[2] = b; g->s.stroke[3] = a; }
static void gc_set_line_width(reef_ui_gc *g, double w) { g->s.lw = w; }
static void gc_set_line_cap(reef_ui_gc *g, int c) { g->s.cap = c; }
static void gc_set_line_join(reef_ui_gc *g, int j) { g->s.join = j; }
static void gc_set_miter(reef_ui_gc *g, double m) { g->s.miter = m; }
static void gc_set_line_dash(reef_ui_gc *g, const double *l, unsigned n, double o) { (void)g; (void)l; (void)n; (void)o; }
static void gc_set_shadow(reef_ui_gc *g, double dx, double dy, double blur, double r, double gr, double b, double a) { (void)g; (void)dx; (void)dy; (void)blur; (void)r; (void)gr; (void)b; (void)a; }
static void gc_fill_path(reef_ui_gc *g, const path_el *el, unsigned n, int eo) { fill_path(g, el, n, eo, g->s.fill); }
static void gc_stroke_path(reef_ui_gc *g, const path_el *el, unsigned n)
{
	poly P = { 0 };
	flatten(g, el, n, &P, 0);
	stroke_poly(g, &P, 0, g->s.stroke);
	poly_free(&P);
}
static void gc_fill_rect(reef_ui_gc *g, double x, double y, double w, double h) { path_el el[5]; rect_path(x, y, w, h, el); fill_path(g, el, 5, 0, g->s.fill); }
static void gc_stroke_rect(reef_ui_gc *g, double x, double y, double w, double h) { path_el el[5]; rect_path(x, y, w, h, el); gc_stroke_path(g, el, 5); }
static void gc_clear_rect(reef_ui_gc *g, double x, double y, double w, double h)
{
	double ax, ay, bx, by;
	int ix, iy;
	mat_apply(g->s.m, x, y, &ax, &ay); mat_apply(g->s.m, x + w, y + h, &bx, &by);
	for (iy = (int)fmax(floor(fmin(ay, by)), g->s.clip[1]); iy < (int)fmin(ceil(fmax(ay, by)), g->s.clip[3]); iy++)
		for (ix = (int)fmax(floor(fmin(ax, bx)), g->s.clip[0]); ix < (int)fmin(ceil(fmax(ax, bx)), g->s.clip[2]); ix++)
			memset(g->px + (size_t)iy * g->stride + (size_t)ix * 4, 0, 4);
}

/* gradients fill the whole clip */
static void stops_at(const double *off, const double *col, unsigned n, double t, double *out)
{
	unsigned i;
	if (n == 0) { out[0] = out[1] = out[2] = out[3] = 0; return; }
	if (t <= off[0]) { memcpy(out, col, 4 * sizeof(double)); return; }
	for (i = 1; i < n; i++)
		if (t <= off[i]) {
			double u = off[i] > off[i - 1] ? (t - off[i - 1]) / (off[i] - off[i - 1]) : 1;
			for (int k = 0; k < 4; k++) out[k] = col[4 * (i - 1) + k] * (1 - u) + col[4 * i + k] * u;
			return;
		}
	memcpy(out, col + 4 * (n - 1), 4 * sizeof(double));
}
static void gc_linear(reef_ui_gc *g, const double *off, const double *col, unsigned n, double x0, double y0, double x1, double y1, int extend)
{
	double ax, ay, bx, by, dx, dy, l2;
	int x, y;
	(void)extend;
	mat_apply(g->s.m, x0, y0, &ax, &ay); mat_apply(g->s.m, x1, y1, &bx, &by);
	dx = bx - ax; dy = by - ay; l2 = dx * dx + dy * dy;
	if (l2 <= 0) return;
	for (y = (int)g->s.clip[1]; y < (int)g->s.clip[3]; y++)
		for (x = (int)g->s.clip[0]; x < (int)g->s.clip[2]; x++) {
			double t = ((x + 0.5 - ax) * dx + (y + 0.5 - ay) * dy) / l2, c[4];
			if (t < 0) t = 0;
			if (t > 1) t = 1;
			stops_at(off, col, n, t, c);
			put_px(g, x, y, c[0], c[1], c[2], c[3] * g->s.alpha);
		}
}
static void gc_radial(reef_ui_gc *g, const double *off, const double *col, unsigned n, double x0, double y0, double r0, double x1, double y1, double r1, int extend)
{
	double cx, cy, s = mat_scale(g->s.m);
	int x, y;
	(void)extend; (void)x0; (void)y0; (void)r0;
	mat_apply(g->s.m, x1, y1, &cx, &cy);
	if (r1 <= 0) return;
	for (y = (int)g->s.clip[1]; y < (int)g->s.clip[3]; y++)
		for (x = (int)g->s.clip[0]; x < (int)g->s.clip[2]; x++) {
			double t = sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy)) / (r1 * s), c[4];
			if (t > 1) t = 1;
			stops_at(off, col, n, t, c);
			put_px(g, x, y, c[0], c[1], c[2], c[3] * g->s.alpha);
		}
}

/* pixels: premultiplied, format 1 RGBA else BGRA; scaled with bilinear sampling into the rectangle (user space, axis aligned) */
static void draw_bitmap(reef_ui_gc *g, const uint8_t *src, int sw, int sh, size_t sstride, int srgba, double x, double y, double w, double h, int mirrored)
{
	double ax, ay, bx, by, sx = mat_scale(g->s.m);
	int ix, iy, x0, y0, x1, y1;
	(void)sx;
	if (sw <= 0 || sh <= 0 || w <= 0 || h <= 0) return;
	mat_apply(g->s.m, x, y, &ax, &ay); mat_apply(g->s.m, x + w, y + h, &bx, &by);
	double dx0 = fmin(ax, bx), dy0 = fmin(ay, by), dx1 = fmax(ax, bx), dy1 = fmax(ay, by);
	x0 = (int)fmax(floor(dx0), g->s.clip[0]); y0 = (int)fmax(floor(dy0), g->s.clip[1]);
	x1 = (int)fmin(ceil(dx1), g->s.clip[2]); y1 = (int)fmin(ceil(dy1), g->s.clip[3]);
	for (iy = y0; iy < y1; iy++)
		for (ix = x0; ix < x1; ix++) {
			double u = (ix + 0.5 - dx0) / (dx1 - dx0) * sw - 0.5, v = (iy + 0.5 - dy0) / (dy1 - dy0) * sh - 0.5, c[4] = { 0, 0, 0, 0 };
			if (mirrored) v = sh - 1 - v;
			int u0 = (int)floor(u), v0 = (int)floor(v);
			double fu = u - u0, fv = v - v0;
			for (int k = 0; k < 4; k++) {
				int uu = u0 + (k & 1), vv = v0 + (k >> 1);
				double wgt = ((k & 1) ? fu : 1 - fu) * ((k >> 1) ? fv : 1 - fv);
				if (uu < 0) uu = 0;
				if (vv < 0) vv = 0;
				if (uu >= sw) uu = sw - 1;
				if (vv >= sh) vv = sh - 1;
				const uint8_t *p = src + (size_t)vv * sstride + (size_t)uu * 4;
				double r = srgba ? p[0] : p[2], gr = p[1], b = srgba ? p[2] : p[0];
				c[0] += r * wgt; c[1] += gr * wgt; c[2] += b * wgt; c[3] += p[3] * wgt;
			}
			if (c[3] <= 0) continue;
			double a = c[3] / 255 * g->s.alpha;
			put_px(g, ix, iy, c[0] / c[3], c[1] / c[3], c[2] / c[3], a);	/* back from premultiplied to the colour put_px multiplies again */
		}
}
static void gc_draw_pixels(reef_ui_gc *g, const void *pixels, int w, int h, size_t stride, int format, double x, double y, double dw, double dh, int mirrored)
{ draw_bitmap(g, pixels, w, h, stride, format == 1, x, y, dw, dh, mirrored); }

typedef struct { uint8_t *px; int w, h; size_t stride; } image_t;
static image_t *image_create(const void *pixels, int w, int h, size_t stride)
{
	image_t *im = malloc(sizeof *im);
	im->w = w; im->h = h; im->stride = (size_t)w * 4;
	im->px = malloc(im->stride * (size_t)h);
	for (int y = 0; y < h; y++) memcpy(im->px + (size_t)y * im->stride, (const uint8_t *)pixels + (size_t)y * stride, im->stride);
	return im;
}
static void image_destroy(image_t *im) { if (im) { free(im->px); free(im); } }
static int gc_draw_image(reef_ui_gc *g, image_t *im, double x, double y, double w, double h, int mirrored)
{ draw_bitmap(g, im->px, im->w, im->h, im->stride, 0, x, y, w, h, mirrored); return 1; }
static void gc_nop(reef_ui_gc *g) { (void)g; }
static reef_ui_gc *gc_create_for_pixels(void *pixels, int w, int h, size_t stride, int format)
{
	reef_ui_gc *g = calloc(1, sizeof *g);
	g->px = pixels; g->w = w; g->h = h; g->stride = stride; g->rgba = format == 1;
	gc_reset(g);
	return g;
}
static void gc_destroy(reef_ui_gc *g) { free(g); }

static void paint(hwin *h)
{
	reef_ui_gc g;
	memset(&g, 0, sizeof g);
	g.px = h->px->px; g.w = h->px->w; g.h = h->px->h; g.stride = h->px->stride;
	h->dirty = 0;
	if (cb.frame) cb.frame(h->ctx);
	gc_reset(&g);
	if (!(h->flags & 2)) { double c[4] = { 1, 1, 1, 1 }; path_el el[5]; rect_path(0, 0, g.w, g.h, el); fill_path(&g, el, 5, 0, c); }
	else memset(g.px, 0, g.stride * (size_t)g.h);
	if (cb.draw) cb.draw(h->ctx, &g, 0, 0, g.w, g.h);
	if (h->has_cbuf) ws_surface_flush(conn, &h->w, h->sid, 0); else ws_win_flush(conn, &h->w);
	if (logging) say("[host] painted window %u\n", h->w.id);
}

/* ------------------------------------------------------------------ text: stb_truetype on the font files of the system (no Apple font) */
typedef struct { stbtt_fontinfo info; uint8_t *data; int ok; } font_t;
static font_t fonts[4];		/* 0 regular, 1 bold, 2 mono, 3 mono bold */
static font_t *font_for(const char *family, int bold)
{
	static const char *const files[4][2] = { { "Inter-Regular.ttf", "DejaVuSans.ttf" }, { "Inter-Bold.ttf", "DejaVuSans-Bold.ttf" }, { "DejaVuSansMono.ttf", "DejaVuSans.ttf" }, { "DejaVuSansMono-Bold.ttf", "DejaVuSans-Bold.ttf" } };
	int mono = family && (strstr(family, "Mono") || strstr(family, "Menlo") || strstr(family, "Courier") || strstr(family, "Monaco") || strstr(family, "mono"));
	int i = (mono ? 2 : 0) + (bold ? 1 : 0);
	font_t *f = &fonts[i];
	if (!f->data && !f->ok) {
		char path[256]; FILE *fp = 0; int k;
		const char *dir = getenv("REEF_FONT_DIR");
		path[0] = 0;
		for (k = 0; k < 2 && !fp; k++) {
			snprintf(path, sizeof path, "%s/%s", dir ? dir : "/usr/share/fonts/reef", files[i][k]);
			fp = fopen(path, "rb");
		}
		if (fp) {
			long n; fseek(fp, 0, SEEK_END); n = ftell(fp); fseek(fp, 0, SEEK_SET);
			f->data = malloc((size_t)n);
			if (fread(f->data, 1, (size_t)n, fp) == (size_t)n && stbtt_InitFont(&f->info, f->data, stbtt_GetFontOffsetForIndex(f->data, 0))) f->ok = 1;
			fclose(fp);
		}
		if (!f->ok) say("reef host: no font file for %s (REEF_FONT_DIR, default /usr/share/fonts/reef)\n", files[i][0]);
		f->ok |= 2;
	}
	return (f->ok & 1) ? f : 0;
}
struct reef_ui_text {
	char *s; font_t *f; double px, scale, c[4];
	double width, ascent, descent;
};
static int utf8(const char *s, int *adv)
{
	const unsigned char *p = (const unsigned char *)s;
	if (p[0] < 0x80) { *adv = 1; return p[0]; }
	if ((p[0] & 0xe0) == 0xc0 && p[1]) { *adv = 2; return (p[0] & 0x1f) << 6 | (p[1] & 0x3f); }
	if ((p[0] & 0xf0) == 0xe0 && p[1] && p[2]) { *adv = 3; return (p[0] & 0x0f) << 12 | (p[1] & 0x3f) << 6 | (p[2] & 0x3f); }
	if ((p[0] & 0xf8) == 0xf0 && p[1] && p[2] && p[3]) { *adv = 4; return (p[0] & 7) << 18 | (p[1] & 0x3f) << 12 | (p[2] & 0x3f) << 6 | (p[3] & 0x3f); }
	*adv = 1; return 0xfffd;
}
static reef_ui_text *text_create(const char *text, const char *family, double size, int bold, int italic, double scale, double r, double g, double b, double a, int kerned)
{
	reef_ui_text *t = calloc(1, sizeof *t);
	const char *p;
	double pen = 0, k;
	int asc, desc, gap, adv, cp, prev = 0;
	(void)italic; (void)kerned;
	t->s = strdup(text ? text : "");
	t->f = font_for(family, bold);
	t->px = size; t->scale = scale > 0 ? scale : 1;
	t->c[0] = r; t->c[1] = g; t->c[2] = b; t->c[3] = a;
	if (!t->f) { t->width = strlen(t->s) * size * 0.55; t->ascent = size * 0.9; t->descent = size * 0.25; return t; }
	k = stbtt_ScaleForMappingEmToPixels(&t->f->info, size);
	stbtt_GetFontVMetrics(&t->f->info, &asc, &desc, &gap);
	t->ascent = asc * k; t->descent = -desc * k;
	for (p = t->s; *p; p += adv) {
		int aw, lsb;
		cp = utf8(p, &adv);
		stbtt_GetCodepointHMetrics(&t->f->info, cp, &aw, &lsb);
		pen += aw * k;
		if (prev) pen += stbtt_GetCodepointKernAdvance(&t->f->info, prev, cp) * k;
		prev = cp;
	}
	t->width = pen;
	return t;
}
static void text_destroy(reef_ui_text *t) { if (t) { free(t->s); free(t); } }
static void text_metrics(reef_ui_text *t, double *w, double *a, double *d) { *w = t->width; *a = t->ascent; *d = t->descent; }
static double text_offset_to_x(reef_ui_text *t, size_t offset)
{
	const char *p; double pen = 0, k; int adv, prev = 0;
	if (!t->f) return offset * t->px * 0.55;
	k = stbtt_ScaleForMappingEmToPixels(&t->f->info, t->px);
	for (p = t->s; *p && (size_t)(p - t->s) < offset; p += adv) {
		int aw, lsb, cp = utf8(p, &adv);
		stbtt_GetCodepointHMetrics(&t->f->info, cp, &aw, &lsb);
		pen += aw * k;
		if (prev) pen += stbtt_GetCodepointKernAdvance(&t->f->info, prev, cp) * k;
		prev = cp;
	}
	return pen;
}
static size_t text_x_to_offset(reef_ui_text *t, double x)
{
	const char *p; double pen = 0, k; int adv;
	if (!t->f) return 0;
	k = stbtt_ScaleForMappingEmToPixels(&t->f->info, t->px);
	for (p = t->s; *p; p += adv) {
		int aw, lsb, cp = utf8(p, &adv);
		stbtt_GetCodepointHMetrics(&t->f->info, cp, &aw, &lsb);
		if (x < pen + aw * k / 2) break;
		pen += aw * k;
	}
	return (size_t)(p - t->s);
}
static void text_font_metrics(const char *family, double size, int bold, int italic, double scale, double *a, double *d, double *l)
{
	font_t *f = font_for(family, bold);
	int asc = 900, desc = -250, gap = 0;
	double k = size / 1000;
	(void)italic; (void)scale;
	if (f) { stbtt_GetFontVMetrics(&f->info, &asc, &desc, &gap); k = stbtt_ScaleForMappingEmToPixels(&f->info, size); }
	*a = asc * k; *d = -desc * k; *l = gap * k;
}
static void draw_glyph(reef_ui_gc *g, font_t *f, double k, int cp, double gx, double baseline, const double *color)
{
	int w, h, xo, yo, ix, iy;
	double fx = gx - floor(gx);
	unsigned char *bm = stbtt_GetCodepointBitmapSubpixel(&f->info, (float)k, (float)k, (float)fx, 0, cp, &w, &h, &xo, &yo);
	if (!bm) return;
	for (iy = 0; iy < h; iy++)
		for (ix = 0; ix < w; ix++) {
			int dx = (int)floor(gx) + xo + ix, dy = (int)floor(baseline) + yo + iy;
			if (dx < g->s.clip[0] || dx >= g->s.clip[2] || dy < g->s.clip[1] || dy >= g->s.clip[3] || dx < 0 || dy < 0 || dx >= g->w || dy >= g->h) continue;
			if (bm[iy * w + ix]) put_px(g, dx, dy, color[0], color[1], color[2], color[3] * g->s.alpha * bm[iy * w + ix] / 255.0);
		}
	stbtt_FreeBitmap(bm, 0);
}
static void gc_draw_text(reef_ui_gc *g, reef_ui_text *t, double x, double y)
{
	const char *p; double pen = 0, k, ox, oy, s = mat_scale(g->s.m);
	int adv, prev = 0;
	if (!t->f) return;
	k = stbtt_ScaleForMappingEmToPixels(&t->f->info, t->px * s);
	mat_apply(g->s.m, x, y, &ox, &oy);
	oy += t->ascent * s;
	for (p = t->s; *p; p += adv) {
		int aw, lsb, cp = utf8(p, &adv);
		stbtt_GetCodepointHMetrics(&t->f->info, cp, &aw, &lsb);
		if (prev) pen += stbtt_GetCodepointKernAdvance(&t->f->info, prev, cp) * k;
		if (cp > 32) draw_glyph(g, t->f, k, cp, ox + pen, oy, t->c);
		pen += aw * k;
		prev = cp;
	}
}

/* ------------------------------------------------------------------ paragraphs: runs of fonts and colours, wrapping at words or characters, alignment, indents, tabs */
typedef struct { size_t start, length; font_t *f; double px, c[4]; int underline; } prun;
typedef struct { size_t start, end; double x, y, height, baseline, width; } pline;
typedef struct { size_t start, length; const char *family; double size; int bold, italic; double red, green, blue, alpha; int underline, kerned; const char *features; } text_run_in;
typedef struct { double width, firstLineIndent, indent, tailIndent; const double *tabs; unsigned tabCount; int alignment; double tabInterval; int wraps; double lineSpacing, minimumLineHeight, maximumLineHeight, lineHeightMultiple, scale; } para_style_in;
typedef struct reef_ui_paragraph { char *text; size_t len; prun *runs; int nruns; para_style_in st; pline *lines; int nlines; } reef_ui_paragraph;

static prun *run_at(reef_ui_paragraph *p, size_t off) { int i; for (i = 0; i < p->nruns; i++) if (off >= p->runs[i].start && off < p->runs[i].start + p->runs[i].length) return &p->runs[i]; return &p->runs[p->nruns ? p->nruns - 1 : 0]; }
static double char_adv(reef_ui_paragraph *p, size_t off, int cp, int prev, double pen_before)
{
	prun *r = run_at(p, off);
	int aw, lsb;
	double k, a;
	if (cp == '\t') {
		double ti = p->st.tabInterval > 0 ? p->st.tabInterval : 36;
		return (floor(pen_before / ti) + 1) * ti - pen_before;
	}
	if (!r->f) return r->px * 0.55;
	k = stbtt_ScaleForMappingEmToPixels(&r->f->info, r->px);
	stbtt_GetCodepointHMetrics(&r->f->info, cp, &aw, &lsb);
	a = aw * k;
	if (prev) a += stbtt_GetCodepointKernAdvance(&r->f->info, prev, cp) * k;
	return a;
}
static reef_ui_paragraph *paragraph_create(const char *text, const text_run_in *runs, unsigned count, const para_style_in *style)
{
	reef_ui_paragraph *p = calloc(1, sizeof *p);
	size_t off = 0;
	unsigned i;
	int cap = 8, adv, cp;
	double width_limit;
	p->text = strdup(text ? text : ""); p->len = strlen(p->text);
	if (style) p->st = *style;
	p->nruns = count ? (int)count : 1;
	p->runs = calloc((size_t)p->nruns, sizeof(prun));
	for (i = 0; i < (unsigned)p->nruns; i++) {
		prun *r = &p->runs[i];
		if (count) {
			r->start = runs[i].start; r->length = runs[i].length; r->px = runs[i].size > 0 ? runs[i].size : 13;
			r->f = font_for(runs[i].family, runs[i].bold);
			r->c[0] = runs[i].red; r->c[1] = runs[i].green; r->c[2] = runs[i].blue; r->c[3] = runs[i].alpha; r->underline = runs[i].underline;
		} else { r->start = 0; r->length = p->len + 1; r->px = 13; r->f = font_for(0, 0); r->c[3] = 1; }
	}
	width_limit = p->st.width > 0 ? p->st.width : 1e30;
	p->lines = malloc((size_t)cap * sizeof(pline));
	double y = 0;
	int first = 1;
	while (1) {
		pline L = { off, off, 0, y, 0, 0, 0 };
		double pen = first ? p->st.firstLineIndent : p->st.indent, asc = 0, desc = 0, gap = 0;
		size_t last_space_end = 0; double pen_at_space = 0;
		int prev = 0;
		size_t o = off;
		int ended = 0;
		double start_pen = pen;
		while (o < p->len) {
			double a;
			cp = utf8(p->text + o, &adv);
			prun *r = run_at(p, o);
			if (cp == '\n') { L.end = o; o += (size_t)adv; ended = 1; break; }
			a = char_adv(p, o, cp, prev, pen);
			if (pen + a > width_limit - (p->st.tailIndent > 0 ? 0 : 0) && o > off && cp != ' ') {
				if (p->st.wraps != 2 && last_space_end > off) { L.end = last_space_end; pen = pen_at_space; o = last_space_end; }
				else L.end = o;
				ended = 1; break;
			}
			if (r->f) {
				int ia, id, ig; double k = stbtt_ScaleForMappingEmToPixels(&r->f->info, r->px);
				stbtt_GetFontVMetrics(&r->f->info, &ia, &id, &ig);
				if (ia * k > asc) asc = ia * k;
				if (-id * k > desc) desc = -id * k;
				if (ig * k > gap) gap = ig * k;
			} else { if (r->px * 0.9 > asc) asc = r->px * 0.9; if (r->px * 0.25 > desc) desc = r->px * 0.25; }
			pen += a; prev = cp; o += (size_t)adv;
			if (cp == ' ') { last_space_end = o; pen_at_space = pen; }
			L.end = o;
		}
		if (!ended) L.end = o;
		if (asc == 0 && desc == 0) { prun *r = run_at(p, off); asc = r->px * 0.9; desc = r->px * 0.25; }
		L.width = pen - start_pen;
		double hgt = asc + desc + p->st.lineSpacing;
		if (p->st.lineHeightMultiple > 0) hgt *= p->st.lineHeightMultiple;
		if (p->st.minimumLineHeight > 0 && hgt < p->st.minimumLineHeight) hgt = p->st.minimumLineHeight;
		if (p->st.maximumLineHeight > 0 && hgt > p->st.maximumLineHeight) hgt = p->st.maximumLineHeight;
		L.height = hgt; L.baseline = asc + (hgt - (asc + desc + p->st.lineSpacing)) ;
		L.x = first ? p->st.firstLineIndent : p->st.indent;
		if (p->st.width > 0 && p->st.alignment) {
			double room = p->st.width - L.x - L.width;
			if (room > 0) L.x += p->st.alignment == 2 ? room / 2 : room;
		}
		if (p->nlines == cap) { cap *= 2; p->lines = realloc(p->lines, (size_t)cap * sizeof(pline)); }
		p->lines[p->nlines++] = L;
		y += hgt; first = 0;
		if (o >= p->len) {
			if (ended && p->len && p->text[p->len - 1] == '\n') {		/* a text that ends with a newline has an empty last line */
				pline E = { o, o, 0, y, hgt, L.baseline, 0 };
				if (p->nlines == cap) { cap *= 2; p->lines = realloc(p->lines, (size_t)cap * sizeof(pline)); }
				p->lines[p->nlines++] = E;
			}
			break;
		}
		off = o;
	}
	return p;
}
static void paragraph_destroy(reef_ui_paragraph *p) { if (p) { free(p->text); free(p->runs); free(p->lines); free(p); } }
static unsigned paragraph_line_count(reef_ui_paragraph *p) { return (unsigned)p->nlines; }
static void paragraph_line(reef_ui_paragraph *p, unsigned i, pline *out)
{
	if (i >= (unsigned)p->nlines) { memset(out, 0, sizeof *out); return; }
	/* the structure of the program: start, length, x, y, height, baseline, width */
	struct { size_t start, length; double x, y, height, baseline, width; } *o = (void *)out;
	o->start = p->lines[i].start; o->length = p->lines[i].end - p->lines[i].start; o->x = p->lines[i].x; o->y = p->lines[i].y;
	o->height = p->lines[i].height; o->baseline = p->lines[i].baseline; o->width = p->lines[i].width;
}
static double paragraph_offset_to_x(reef_ui_paragraph *p, unsigned i, size_t offset)
{
	pline *L; size_t o; double pen; int prev = 0, adv;
	if (i >= (unsigned)p->nlines) return 0;
	L = &p->lines[i]; pen = 0;
	for (o = L->start; o < L->end && o < offset; o += (size_t)adv) {
		int cp = utf8(p->text + o, &adv);
		pen += char_adv(p, o, cp, prev, pen + (i == 0 ? p->st.firstLineIndent : p->st.indent)); prev = cp;
	}
	return L->x + pen;
}
static size_t paragraph_x_to_offset(reef_ui_paragraph *p, unsigned i, double x)
{
	pline *L; size_t o; double pen; int prev = 0, adv;
	if (i >= (unsigned)p->nlines) return 0;
	L = &p->lines[i]; pen = L->x;
	for (o = L->start; o < L->end; o += (size_t)adv) {
		int cp = utf8(p->text + o, &adv);
		double a = char_adv(p, o, cp, prev, pen - L->x + (i == 0 ? p->st.firstLineIndent : p->st.indent));
		if (x < pen + a / 2) return o;
		pen += a; prev = cp;
	}
	return L->end;
}
static void gc_draw_paragraph(reef_ui_gc *g, reef_ui_paragraph *p, double x, double y)
{
	double s = mat_scale(g->s.m), ox, oy;
	int li;
	mat_apply(g->s.m, x, y, &ox, &oy);
	for (li = 0; li < p->nlines; li++) {
		pline *L = &p->lines[li]; size_t o; double pen = 0; int prev = 0, adv;
		for (o = L->start; o < L->end; o += (size_t)adv) {
			int cp = utf8(p->text + o, &adv);
			prun *r = run_at(p, o);
			double a = char_adv(p, o, cp, prev, pen + (li == 0 ? p->st.firstLineIndent : p->st.indent));
			if (r->f && cp > 32 && cp != '\t') draw_glyph(g, r->f, stbtt_ScaleForMappingEmToPixels(&r->f->info, r->px * s), cp, ox + (L->x + pen) * s, oy + (L->y + L->baseline) * s, r->c);
			if (r->underline) { double u[4] = { r->c[0], r->c[1], r->c[2], r->c[3] }; path_el el[5]; double sv[6]; memcpy(sv, g->s.m, sizeof sv); rect_path(x + L->x + pen, y + L->y + L->baseline + 1.5, a, 1, el); fill_path(g, el, 5, 0, u); }
			pen += a; prev = cp;
		}
	}
}

/* ------------------------------------------------------------------ the table */
static const void *reef_table(void)
{
	int i;
	static int built;
	if (built) return table;
	built = 1;
	table[0] = (void *)24;
	for (i = 0; i < 317; i++) table[1 + i] = stubs[i];
	put("hostInitialize", host_initialize); put("hostLoopDescriptor", host_loop_descriptor); put("hostLoopDispatch", host_loop_dispatch);
	put("hostIsHeadless", host_is_headless); put("hostMainScreenSize", host_main_screen_size); put("hostMainScale", host_main_scale);
	put("systemFontFamily", system_font_family); put("hostIsDark", host_is_dark); put("hostHighlightColor", host_highlight_color); put("hostTextColor", host_text_color);
	put("hostWindowCreate", host_window_create); put("hostWindowDestroy", host_window_destroy); put("hostWindowSetTitle", host_window_set_title);
	put("hostWindowResize", host_window_resize); put("hostWindowSetMinimumSize", host_window_ignore_size); put("hostWindowSetMaximumSize", host_window_ignore_size); put("hostWindowShow", host_window_show); put("hostWindowRequestPaint", host_window_request_paint);
	put("hostWindowSize", host_window_size); put("hostWindowScale", host_window_scale); put("hostWindowIsActive", host_window_is_active);
	put("hostWindowActivate", host_window_activate); put("hostWindowSetCursor", host_window_set_cursor); put("hostWindowSavePng", host_window_save_png);
	put("hostWindowSetPosition", host_window_set_position); put("hostWindowPosition", host_window_position);
	put("hostStatusItemsSupported", host_status_items_supported); put("hostWindowHide", host_window_hide); put("hostWindowIsTransparent", host_window_is_transparent);
	put("hostWindowRequestPaintRect", host_window_request_paint_rect); put("hostWindowSetOpacity", host_window_set_opacity); put("hostWindowSetContext", host_window_set_context);
	put("hostThreadId", host_thread_id); put("hostScreenCount", host_screen_count); put("hostScreenGeometry", host_screen_geometry);
	put("gcSave", gc_save); put("gcRestore", gc_restore); put("gcConcat", gc_concat); put("gcSetTransform", gc_set_transform); put("gcTransform", gc_transform);
	put("gcDeviceScale", gc_device_scale); put("gcClipToRect", gc_clip_to_rect); put("gcClipToPath", gc_clip_to_path); put("gcResetClip", gc_reset_clip);
	put("gcClipBounds", gc_clip_bounds); put("gcSetAlpha", gc_set_alpha); put("gcSetComposite", gc_set_composite); put("gcSetAntialias", gc_nop_int);
	put("gcSetSmoothing", gc_nop_int); put("gcSetFillColor", gc_set_fill); put("gcSetStrokeColor", gc_set_stroke); put("gcSetLineWidth", gc_set_line_width);
	put("gcSetLineCap", gc_set_line_cap); put("gcSetLineJoin", gc_set_line_join); put("gcSetMiterLimit", gc_set_miter); put("gcSetLineDash", gc_set_line_dash);
	put("gcSetShadow", gc_set_shadow); put("gcFillPath", gc_fill_path); put("gcStrokePath", gc_stroke_path); put("gcFillRect", gc_fill_rect);
	put("gcStrokeRect", gc_stroke_rect); put("gcClearRect", gc_clear_rect); put("gcFillLinearGradient", gc_linear); put("gcFillRadialGradient", gc_radial);
	put("gcDrawPixels", gc_draw_pixels); put("imageCreate", image_create); put("imageDestroy", image_destroy); put("gcDrawImage", gc_draw_image);
	put("gcBeginGroup", gc_nop); put("gcEndGroup", gc_nop); put("gcDrawText", gc_draw_text); put("gcCreateForPixels", gc_create_for_pixels); put("gcDestroy", gc_destroy);
	put("textCreate", text_create); put("textDestroy", text_destroy); put("textMetrics", text_metrics); put("textOffsetToX", text_offset_to_x);
	put("textXToOffset", text_x_to_offset); put("textFontMetrics", text_font_metrics);
	put("paragraphCreate", paragraph_create); put("paragraphDestroy", paragraph_destroy); put("paragraphLineCount", paragraph_line_count); put("paragraphLine", paragraph_line);
	put("paragraphOffsetToX", paragraph_offset_to_x); put("paragraphXToOffset", paragraph_x_to_offset); put("gcDrawParagraph", gc_draw_paragraph);
	(void)host_window_nop;
	return table;
}

EXPORT const void *reef_appkit_host_interface(int version) { return version == 24 ? reef_table() : 0; }
