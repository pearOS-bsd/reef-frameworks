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
| `docs/SHIM.md` | the host table (`reef_host`) offsets and how `reef_host_symbol` maps Linux library names |

    sh test/check.sh                 # needs clang, ld64.lld, llvm-nm, python3, ar, tar, xz
    sh tools/extract.sh /opt/reef    # then: python3 tools/reef_patch.py tree /opt/reef /opt/reef-pearos

Our code: BSD-2-Clause.  Reef's files keep their licences.  Author of the frameworks: Reion Wong (see `NOTICE`).
