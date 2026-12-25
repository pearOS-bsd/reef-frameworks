# The lab root and its tests

`test/lab/build-root.sh DIR` builds, on a FreeBSD VM and from sources, a root directory that holds no Apple file:

| piece | from |
|---|---|
| dyld and the whole `/usr/lib` (libSystem and everything it re-exports, libobjc, libc++) | `libsystem/tools/full.sh` with the main branches of dyld, libdispatch, libxpc, libcxx, libobjc |
| libicucore and its data; libz, libbz2, liblzma, libxml2, libsqlite3, libiconv | release tarballs of `pearOS-bsd/thirdparty` (`icu-78.1`, `cache-libs`) |
| Reef's frameworks and Swift libraries | `upstream/reef` unpacked and patched by `tools/reef_patch.py`; `CF=own` builds `pearOS-bsd/CoreFoundation` in place of Reef's |
| `libSystem.R`, `libobjc.R` | `shim/` (the host table, the Linux names of the run loop over kqueue, inotify, the block classes) |
| `libwsclient.dylib` | `pearOS-bsd/WindowServer` (`demo/build-macho.sh`) |
| the AppKit host | `host/` |

Run a program in it: `sh test/lab/run.sh ROOT 30 /usr/local/bin/t_foundation 3` (a chroot with `kern.darwinator.use_cache=0` for the length of the run;
the sysctl is restored after, a lock keeps two runs apart).  A window: `sh test/lab/ws-run.sh ROOT OUT 4 WSBIN TOOLDIR /usr/local/bin/t_appkit 4 9`
starts a private headless window server inside the root, runs the program, lists the windows and takes a screenshot.  `AFTER="wsclick 220 487; wskey 4 34"`
sends input before the screenshot.  `check-root.sh` is what CI runs.

## CI
`.github/workflows/lab.yml` builds the whole root from sources on a GitHub FreeBSD 14.5 VM (darwinator.ko built there, about 10 minutes), runs `check-root.sh` (Foundation 14 cases, run loop, epoll, an NSWindow on a private window server, the demo with three button clicks)
and uploads screenshots and logs as the artifact `lab-results`.  Green: run 49540501222 (2026-12-15).  `hygiene` and `build and test` (shim, patch tool, unpack and check of every Mach-O file) run on every push.

## Re-check on 2026-12-25 (main branches, private VM)
The recipe of 2026-12-15 did not run on today's libraries: every program died with `SIGILL`, because `libSystem.R` called `libdispatch_init()` a second time (our libSystem's
initializer does it now).  The stubs of `shim/gap.c` (CommonCrypto, DNSService, user database, resolver, os_log, copyfile ...) hid the real functions from Reef's frameworks;
all but inotify are removed, as are the stopgap builds of zlib, libunwind and libm.  After that: Foundation 14 of 14, epoll, run loop, the NSWindow and the demo pass.

## Results (2026-12-15, lab VM, use_cache=0)
* Foundation of Reef on our libraries: 15 of 15 small cases (`t_foundation 1..15`: NSArray, NSNumber, NSDictionary, NSMutableDictionary, NSJSONSerialization,
  NSFileManager, NSDate, base64, NSRunLoop, NSURL, NSPredicate, NSNumberFormatter, NSLocale, NSRegularExpression, NSTimeZone).
* CoreFoundation run loop: one-shot and repeating timers, `CFRunLoopStop`, a run with nothing to do (`t_runloop`); epoll, eventfd, timerfd on kqueue (`t_epoll`).
* A small AppKit program (`t_demo`: label, text field, push button, check box; the button's target-action is a class made at run time): three clicks run the action three
  times and the label changes, the check box toggles, typed text lands in the field (`docs/img/appkit-demo.png`; the application's own loop `[NSApp run]` is needed for
  the button's tracking).
* `[NSApplication sharedApplication]`, an `NSWindow` and an `NSTextField` on a private WindowServer: `docs/img/nswindow-nstextfield.png`; a click and five key presses
  typed into the field: `docs/img/nstextfield-typed.png`.

## What was wrong, and what fixed it
* The `SIGBUS` of `+[NSApplication sharedApplication]`: the experiment's stub for the libSystem name `reef_host` was a function; AppKit reads `reef_host` as a pointer to the
  host table and loaded instruction bytes from it.  `libSystem.R` defines it as a pointer to a table.
* The two dictionary cases (`-[__NSStackBlock__ copyWithZone:]`): Foundation sends messages to blocks; on the Mac the classes of blocks (`NSBlock`, `__NSStackBlock__`,
  `__NSMallocBlock__`, `__NSGlobalBlock__`) live on the arrays `_NSConcreteStackBlock` ... of libsystem_blocks (in the dyld cache, which objc treats as known).
  Without the cache the arrays were empty memory.  `libobjc.R` initialises the classes in place with `objc_initializeClassPair`.
* The run loop: Reef's CoreFoundation is swift-corelibs built with `-D__linux__` and calls `epoll_*`, `eventfd`, `timerfd_*`, `ppoll` with Linux's numbers and packed
  `epoll_event`.  `shim/linux_io.c` implements them over kqueue (a timerfd is a kqueue with one timer; kqueues nest).  Rebuilding CoreFoundation with Mach ports
  (the `CoreFoundation` repository) stays the goal; this keeps Reef's own binary working meanwhile.
* The libSystem gaps (compiler-rt 128 bit division, os_log, getsectiondata, memset_pattern16, select, DNSService*, CommonCrypto, libunwind, libm ...) are in `shim/gap.c` and the
  three `test/lab/build-*.sh` and must move to the libraries that own them.
* `libdispatch_init()` is not called by our libSystem's initializer yet (it is by Apple's: it starts libobjc through `_os_object_init`); `libSystem.R` calls it.

## Next
1. Move the stopgaps to their owners (libm, libunwind, compiler-rt, os_log, libsystem_info, `libdispatch_init` in libSystem's initializer, the block classes).
2. CoreFoundation on Mach ports: our `CoreFoundation` repository builds (107 of 107 files) and has 815 of the 822 names that Reef's frameworks import from CoreFoundation; the 7
   missing are `__CFCalendarCreateDateByAddingDateComponentsToDate`, `__CFCalendarGetNextWeekend`, `__CFCalendarIsDateInWeekend`, `__CFLocaleCopyListPatterns`,
   `_OBJC_EHTYPE_$_NSException`, `_reefTypeSize` and `__CFRunLoopWatchDescriptor`.  Reef's AppKit gives its host descriptor to the run loop with the last one and makes a
   version 1 source around it: on Mach ports that descriptor needs a bridge to a Mach port.
3. More host entries: menus and the status item on our real Mac protocols, the clipboard, drag and drop, `face*` for CoreText, planes and glass, scale 2.
4. A SwiftUI hello window on the same root.
