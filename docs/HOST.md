# The AppKit host of pearOS (host/reef_host.c)

Reef's AppKit, CoreGraphics, CoreText and QuartzCore reach display, input, 2D drawing and fonts through one table of 317 functions that
`reef_appkit_host_interface(24)` returns (version 24, the number is the first word of the table, then the 317 pointers in the order of
`host/names.inc`).  On Linux that is `libreef-appkit-host.so` on a Wayland toolkit.  Here it is `libreef-appkit-host.so.dylib`, a Mach-O
library of ours in `/usr/lib/reef-host`: `reef_host_symbol("@root/host/libreef-appkit-host.so", "reef_appkit_host_interface")` of
`libSystem.R` finds it (see SHIM.md).

## What is implemented (84 entries)
| group | entries | how |
|---|---|---|
| start, loop, screen | `hostInitialize`, `hostLoopDescriptor`, `hostLoopDispatch`, `hostIsHeadless`, `hostMainScreenSize`, `hostMainScale`, `systemFontFamily`, `hostIsDark`, colours, `hostScreenCount`, `hostScreenGeometry` | a connection to our WindowServer through `libwsclient`; the loop descriptor is a kqueue that holds the window server's event channel and a wake-up pipe, so the run loop of CoreFoundation (epoll over kqueue) wakes for both |
| windows | create, destroy, title, show, hide, size, scale, position, activate, paint requests, opacity, cursor | `ws_win_create` (the window server's shared memory backing store), `ws_win_order`, `ws_win_flush`; a resize makes a new shared buffer (`ws_cbuf_create`), binds it to the window surface and changes the frame |
| input | pointer (move, press, release, enter, leave, clicks, buttons), scroll, keys | window server events; the Mac's virtual key codes become xkb keysyms, evdev codes and UTF-8 text, the CGEventFlags become the toolkit's modifier bits; a key with text is also given to the `text` callback (Reef's AppKit inserts text from there) |
| 2D context (`gc*`) | save, restore, transforms, rectangle clips (path clips use the bounds), colours, alpha, fills, strokes (butt, round and square caps, round joins), rectangles, linear and radial gradients, pixels, images | a software rasteriser on premultiplied BGRA: 5 sub-scanlines per row with exact horizontal coverage |
| paragraphs | `paragraphCreate`, `paragraphLineCount`, `paragraphLine`, `paragraphOffsetToX`, `paragraphXToOffset`, `gcDrawParagraph` | runs of fonts and colours, wrapping at words or characters, alignment, indents, tabs, underline (NSTextView with wrapping works, `docs/img/appkit-more.png`) |
| text | `textCreate`, `textMetrics`, `textOffsetToX`, `textXToOffset`, `textFontMetrics`, `gcDrawText` | `stb_truetype` (public domain, `upstream/stb`) on font files of the system under `/usr/share/fonts/reef` (Inter and DejaVu Sans Mono, both free licences; no Apple font) |

Every other entry is a stub that returns 0 (in `rax` and `xmm0`) and, with `REEF_HOST_LOG=1`, prints its name on the first call.  What one
NSWindow with an NSTextField asks for beyond the list above: `hostInstanceSetShownInDock`, `hostWindowSetPlacement`,
`hostWindowSetTransientParent`, `hostWindowSetUserResizable`, `hostWindowSetMinimumSize`, `hostWindowSetMaximumSize`, `hostWindowSetTextInput`,
`hostWindowFrameStatistics`, `hostFrameClockCreate`; a main menu adds `hostMenuCreate`, `hostMenuSetItems`, `hostMenuSetMain` (they must end on our real menu bar protocol, not D-Bus).  The next entries are chosen by what real programs log.

## Not done yet
Path clips (rounded clips), dashes, shadows, blend modes other than source-over, groups and masks, the fonts of `CoreText` (`face*`, glyph shaping), PDF, drag and drop, the clipboard, menus (the menu bar and `NSStatusItem` must use our real Mac protocols, not D-Bus),
sound, video, OpenGL, planes and glass (to be done on `QuartzCore` and `Solarium`), more than one screen, scale factors above 1.

Rule 8a of the project applies: this table is an interface inside pearOS between Mach-O frameworks and a native library.  What the outside
world sees (windows, pasteboard, drag, menus, Apple events, XPC) must be the real Apple protocols, so the entries for those call our real
implementations, never an invented one.
