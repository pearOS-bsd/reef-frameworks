# reef-frameworks

Reef's own Mach-O frameworks (AppKit, Foundation, CoreFoundation, CoreGraphics, CoreText, QuartzCore, SwiftUI, Combine ... from the
published package `cutefish-reef`, BSD-3-Clause, by Reion Wong) as the shortcut for the middle layer of pearOS BSD, plus what is
needed to run them on our own libSystem, libobjc and libdispatch under darwinator with `kern.darwinator.use_cache=0`.

Layer: 2 (core frameworks) with a piece of 3 (the host library for windows and input).  Evaluation and decision:
`docs/development/REEF-FRAMEWORKS.md` in pearOS-bsd/docs.

| path | what |
|---|---|
| `upstream/reef/` | the package `.deb` unchanged, its sha256, its licence texts and the APSL source (see `PROVENANCE.md`, `NOTICE`) |
| `shim/libSystem.R.c` | `/usr/lib/libSystem.R.dylib`: the 15 libSystem names only Reef's libSystem has (`epoll_*`, `eventfd*`, `timerfd_*`, `ppoll`, `reef_host`, `reef_host_symbol`, `reef_allocate_low`, `reef_report_unsupported`, `__reef_*`); re-exports our libSystem.B |
| `shim/libobjc.R.c` | `/usr/lib/libobjc.R.dylib`: `_reefTraceRetainsOf`, `_reefTraceRetainsOfPrefix`; re-exports our libobjc.A |
| `tools/reef_patch.py` | rewrites the dylib load commands of a copy of the Reef tree (libSystem.B -> libSystem.R, libobjc.A -> libobjc.R; same length, no byte of code changes) |
| `tools/extract.sh` | checks the sha256 and unpacks the package |
| `test/check.sh` | CI on Linux: builds the shims, checks the exported names, unpacks, patches the whole tree, checks every Mach-O file |
| `host/reef_host.c` | the AppKit host for pearOS (`libreef-appkit-host.so.dylib`): 84 of the 317 table entries: windows, input, a software 2D context, paragraphs and text on stb_truetype, on `libwsclient` |
| `test/lab/` | the lab root builder (`build-root.sh`), `run.sh` (chroot with `use_cache=0`, restored), `ws-run.sh` (private window server + screenshot + input), the test programs, `check-root.sh` (CI) |
| `docs/SHIM.md` | the host table (`reef_host`) offsets and how `reef_host_symbol` maps Linux library names |

    sh test/check.sh                 # needs clang, ld64.lld, llvm-nm, python3, ar, tar, xz
    sh tools/extract.sh /opt/reef    # then: python3 tools/reef_patch.py tree /opt/reef /opt/reef-pearos

Our code: BSD-2-Clause.  Reef's files keep their licences.  Author of the frameworks: Reion Wong (see `NOTICE`).

## State (2026-12-15)
Reef's Foundation and CoreFoundation run on our own libSystem, libobjc and libdispatch with the dyld cache refused (15 of 15 cases, run loop, timers); Reef's AppKit shows
windows, a text field, a button, a check box, a text view, a slider, a pop-up button and more through the host in `host/`, takes clicks and typed text, and resizes.  No file of Apple's is
in the root.  Details, causes of the three failures of the first experiment, what is still stopgap and what is next: `docs/LAB.md`, `docs/HOST.md`, `docs/SHIM.md`.

![an NSWindow with controls](docs/img/appkit-demo.png)
![an NSTextView](docs/img/appkit-more.png)
