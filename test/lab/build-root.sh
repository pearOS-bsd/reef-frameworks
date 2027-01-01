#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# The whole lab root on a FreeBSD VM, from sources on the main branches: the /usr/lib of libsystem/tools/full.sh (dyld, libSystem, libobjc, libdispatch,
# libxpc, libc++), the ICU and cache-libs of thirdparty, Reef's frameworks (patched copy), the shims, libwsclient and the AppKit host, plus the test
# programs.  Nothing of Apple's is in the root.
#   sh test/lab/build-root.sh DIR
#   needs in SRC (default DIR/src) checkouts of: dyld libsystem libobjc libdispatch libxpc libcxx WindowServer SkyLight; CoreFoundation for CF=own
#   CF=reef (default) keeps Reef's CoreFoundation; CF=own puts pearOS-bsd/CoreFoundation in its place
#   OWN=folder  pearOS' own builds put over Reef's: each OWN/X.framework takes the place of X.framework (SystemConfiguration with Network, Security,
#   CFNetwork, IOKit, the Foundation that re-exports CFNetwork ...), and OWN/usr and OWN/System are copied over the root (Security's libs/build.sh)
#   ICU_TGZ, CACHE_LIBS_TGZ: release tarballs of pearOS-bsd/thirdparty (downloaded when not set)
#   llvm21 (pkg install llvm21), python3, git.  Results: DIR/root (chroot it, see run.sh and ws-run.sh)
set -e
R=$(cd "$(dirname "$0")/../.." && pwd); D=$(mkdir -p "$1" && cd "$1" && pwd); S=${SRC:-$D/src}; W=$D/W; ROOT=$D/root
CLANG=/usr/local/llvm21/bin/clang
THIRD=https://github.com/pearOS-bsd/thirdparty/releases/download
[ -n "$ICU_TGZ" ] || { ICU_TGZ=$D/icu.tar.gz; [ -f $ICU_TGZ ] || fetch -q -o $ICU_TGZ $THIRD/icu-78.1/libicucore-pearos-x86_64.tar.gz; }
[ -n "$CACHE_LIBS_TGZ" ] || { CACHE_LIBS_TGZ=$D/cache-libs.tar.gz; [ -f $CACHE_LIBS_TGZ ] || fetch -q -o $CACHE_LIBS_TGZ $THIRD/cache-libs/cache-libs-x86_64.tar.gz; }
LLVM=${LLVM_DIR:-$D/llvm}
if [ ! -d $LLVM/libcxxabi ]; then
	git clone -q --depth 1 --filter=blob:none --sparse -b "llvmorg-$($CLANG -dumpversion)" https://github.com/llvm/llvm-project $LLVM
	git -C $LLVM sparse-checkout set libcxx/include libcxx/src libcxxabi/include libcxxabi/src libunwind/include libunwind/src libc compiler-rt/include compiler-rt/lib/builtins
fi
mkdir -p $ROOT
[ -f $ROOT/usr/lib/libobjc.A.dylib ] && [ -f $ROOT/usr/lib/libSystem.B.dylib ] || sh $S/libsystem/tools/full.sh $S/dyld $W $ROOT $S/libdispatch $S/libxpc $S/libcxx $LLVM $S/libobjc > $D/full.log 2>&1 || { tail -30 $D/full.log; exit 1; }
ln -sf libSystem.B.dylib $ROOT/usr/lib/libSystem.dylib
# only the leaf libraries of cache-libs (the others, libcups among them, need frameworks that this root does not have)
mkdir -p $D/cache-libs; tar -C $D/cache-libs -xzf $CACHE_LIBS_TGZ
for l in libz libbz2 liblzma libxml2 libsqlite3 libiconv libcharset libresolv; do cp -P $D/cache-libs/usr/lib/$l.* $ROOT/usr/lib/ 2>/dev/null || true; done
tar -C $ROOT --no-same-owner -xzf $ICU_TGZ
# Reef's frameworks: unpack, patch a copy, overlay.  What we build or ship ourselves stays: no file of usr/lib that the root already has is replaced
sh $R/tools/extract.sh $D/reef > /dev/null
rm -rf $D/reef-patched; python3 $R/tools/reef_patch.py tree $D/reef $D/reef-patched | tail -1
cp -R $D/reef-patched/System $ROOT/
for f in $D/reef-patched/usr/lib/*; do
	[ -e $ROOT/usr/lib/$(basename $f) ] && [ $(basename $f) != swift ] || cp -R $f $ROOT/usr/lib/
done
if [ "${CF:-reef}" = own ]; then
	FW=$ROOT/System/Library/Frameworks/CoreFoundation.framework
	CC=$CLANG python3 $S/CoreFoundation/tools/build.py $D/cf --apple-branches --work $W --install-name /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation \
		--syslibroot $ROOT --needed $ROOT/usr/lib/libSystem.B.dylib --needed $ROOT/usr/lib/libobjc.A.dylib --needed $ROOT/usr/lib/libicucore.A.dylib > $D/cf.log 2>&1 || { tail -20 $D/cf.log; exit 1; }
	rm -rf $FW; mkdir -p $FW/Versions/A; cp $D/cf/CoreFoundation $FW/Versions/A/; ln -s A $FW/Versions/Current; ln -s Versions/Current/CoreFoundation $FW/CoreFoundation
	if [ -d $D/cf/Resources ]; then cp -R $D/cf/Resources $FW/Versions/A/; ln -s Versions/Current/Resources $FW/Resources; fi
fi
if [ -n "$OWN" ]; then
	old=$(mktemp -d "$D/replaced.XXXXXX")	# Reef's, kept aside
	for f in "$OWN"/*.framework; do
		[ -d "$f" ] || continue
		t="$ROOT/System/Library/Frameworks/${f##*/}"
		[ ! -e "$t" ] || mv "$t" "$old/"
		cp -R "$f" "$t"
	done
	for d in usr System; do [ ! -d "$OWN/$d" ] || cp -R "$OWN/$d/" "$ROOT/$d/"; done
fi
# the shims against the root, then the root finished
CC=$CLANG LD64=/usr/local/llvm21/bin/ld64.lld gmake -B -C $R/shim SYSROOT=$ROOT OUT=$D/shimout > $D/shim.log 2>&1 || { tail -20 $D/shim.log; exit 1; }
sh $S/WindowServer/demo/build-macho.sh $ROOT $W $S/SkyLight > $D/wsclient.log 2>&1 || { tail -20 $D/wsclient.log; exit 1; }
cp $D/shimout/usr/lib/libSystem.R.dylib $D/shimout/usr/lib/libobjc.R.dylib $ROOT/usr/lib/
sh $R/test/lab/build-host.sh $R $W $ROOT $S/WindowServer $S/SkyLight
sh $R/test/lab/mkroot.sh $R $W $ROOT $D/shimout
echo "lab root: $ROOT"
