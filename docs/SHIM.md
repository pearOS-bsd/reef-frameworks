# The shim

Reef's frameworks were linked against Reef's libSystem, which makes Linux system calls and exports 62 names that Apple's libSystem
does not have.  The frameworks that matter use 15 of them (measured with `docs/development/REEF-FRAMEWORKS.md` section 5):

| names | used by | here |
|---|---|---|
| `epoll_create1 epoll_ctl epoll_wait eventfd eventfd_write ppoll timerfd_create timerfd_settime` | CoreFoundation's run loop (swift-corelibs built with `-D__linux__`) | return -1 with `ENOSYS`.  The fix is a run loop on Mach ports (step 2 of the plan) |
| `reef_host` | CoreGraphics, AppKit, libobjc | pointer to a 0x800 byte table; slots below |
| `reef_host_symbol`, `reef_allocate_low`, `reef_report_unsupported`, `__reef_loader_path`, `__reef_launch_items`, `__reef_opened_as_application` | all wrappers | implemented, see below |

Table slots (found by disassembling Reef's libSystem and its callers): `0x250` host_symbol(library, name), `0x268` allocate_low(size),
`0x580` loader path (a `char *`, from `$REEF_ROOT`, default `/`), `0x588` launch items (NULL: none; not NULL means "opened as an application"),
`0x5d0` report_unsupported(message).  libobjc also reads `0x240` and `0x248` (tracing hooks, optional: left NULL; we use our own libobjc).

`reef_host_symbol(library, name)`: `library` is what Reef's Linux build passed to `dlopen`: `@root/host/libreef-appkit-host.so`,
`libz.so.1`, `libicuuc.so.76:libicui18n.so.76` (alternatives separated by `:`).  The directory part is dropped and the file
`$REEF_HOST_DIR/<basename>.dylib` (default `/usr/lib/reef-host`) is opened with `dlopen`; `libc.so.*` means the process itself.
So the AppKit host is `/usr/lib/reef-host/libreef-appkit-host.so.dylib`, and zlib, ICU, sqlite, libxml2, curl ... come from
thirdparty builds installed under the same names.
