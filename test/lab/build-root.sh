#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# The whole lab root on a FreeBSD VM, from sources: our libSystem, dyld, libobjc, libdispatch, libunwind, libm, zlib, the ICU of thirdparty, Reef's frameworks
# (patched copy), the shims, libwsclient and the AppKit host, plus the test programs.  Nothing of Apple's is in the root.
#   sh test/lab/build-root.sh DIR
#   needs in SRC (default DIR/src) checkouts of: dyld libsystem (feat/no-mac-m1) libobjc (feat/objc4) libdispatch (feat/macho-dylib) WindowServer (feat/no-mac-m1) SkyLight
#   ICU_TGZ: libicucore-pearos-x86_64.tar.gz, the artifact of the CI of pearOS-bsd/thirdparty (branch icu), the only piece that needs a Mac to build
#   llvm21 (pkg install llvm21), python3, git.  Build time: about 25 minutes on 8 cores.  Results: DIR/root (chroot it, see run.sh and ws-run.sh)
set -e
R=$(cd "$(dirname "$0")/../.." && pwd); D=$(mkdir -p "$1" && cd "$1" && pwd); S=${SRC:-$D/src}; W=$D/W; ROOT=$D/root
[ -n "$ICU_TGZ" ] || { echo "ICU_TGZ is not set"; exit 1; }
mkdir -p $ROOT
[ -f $ROOT/usr/lib/libSystem.B.dylib ] || sh $S/libsystem/tools/build.sh $S/dyld $W $ROOT > $D/libsystem.log 2>&1 || { tail -30 $D/libsystem.log; exit 1; }
[ -f $ROOT/usr/lib/libobjc.A.dylib ] || sh $S/libobjc/tools/build.sh $S/dyld $W $ROOT > $D/libobjc.log 2>&1 || { tail -30 $D/libobjc.log; exit 1; }
[ -f $ROOT/usr/lib/system/libdispatch.dylib ] || sh $S/libdispatch/tools/build.sh $W $ROOT > $D/libdispatch.log 2>&1 || { tail -30 $D/libdispatch.log; exit 1; }
ln -sf libSystem.B.dylib $ROOT/usr/lib/libSystem.dylib	# ld's -lSystem of the stopgap builds below
# LLVM's libunwind sources are not in the sparse checkout of the libsystem work
(cd $W/llvm-libcxx && git sparse-checkout add libunwind/src >/dev/null 2>&1) || true
sh $R/test/lab/build-zlib.sh $W $ROOT
sh $R/test/lab/build-unwind.sh $W $ROOT
sh $R/test/lab/build-libm.sh $W $ROOT
# Reef's frameworks: unpack, patch a copy, overlay (our own libSystem, libobjc, libdispatch, libicucore stay)
sh $R/tools/extract.sh $D/reef > /dev/null
rm -rf $D/reef-patched; python3 $R/tools/reef_patch.py tree $D/reef $D/reef-patched | tail -1
cp -R $D/reef-patched/System $ROOT/
for f in $D/reef-patched/usr/lib/*; do case $(basename $f) in libicucore.A.dylib|libz.1.dylib|libz.dylib|libobjc.A.dylib) ;; *) cp -R $f $ROOT/usr/lib/ ;; esac; done
cp -R $D/reef-patched/usr/lib/swift $ROOT/usr/lib/ 2>/dev/null || true
mkdir -p $D/icu && tar xzf "$ICU_TGZ" -C $D/icu
cp $D/icu/usr/lib/libicucore.A.dylib $ROOT/usr/lib/; mkdir -p $ROOT/usr/share; cp -R $D/icu/usr/share/icu $ROOT/usr/share/
# the shims against the root, then the root finished
CC=/usr/local/llvm21/bin/clang LD64=/usr/local/llvm21/bin/ld64.lld gmake -C $R/shim SYSROOT=$ROOT OUT=$D/shimout EXTRA="usr/lib/system/libdispatch.dylib usr/lib/system/libunwind.dylib usr/lib/system/libsystem_m.dylib" > $D/shim.log 2>&1 || { tail -20 $D/shim.log; exit 1; }
sh $S/WindowServer/demo/build-macho.sh $ROOT $W $S/SkyLight > $D/wsclient.log 2>&1 || { tail -20 $D/wsclient.log; exit 1; }
cp $D/shimout/usr/lib/libSystem.R.dylib $D/shimout/usr/lib/libobjc.R.dylib $ROOT/usr/lib/
sh $R/test/lab/build-host.sh $R $W $ROOT $S/WindowServer $S/SkyLight
sh $R/test/lab/mkroot.sh $R $W $ROOT $D/shimout
echo "lab root: $ROOT"
