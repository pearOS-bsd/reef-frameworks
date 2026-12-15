#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Finish a lab root on the FreeBSD VM: shims in, our own libobjc pointed at libSystem.R (it also needs the _Unwind_* of libunwind), test programs built.
#   sh test/lab/mkroot.sh REPO WORK ROOT SHIMOUT
R=$1; W=$2; ROOT=$3; S=$4
CC=${CC:-/usr/local/llvm21/bin/clang}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}
cp $S/usr/lib/libSystem.R.dylib $S/usr/lib/libobjc.R.dylib $ROOT/usr/lib/ || exit 1
# our own libraries (libobjc, the ICU of thirdparty) link Apple's umbrella /usr/lib/libSystem.B.dylib: here they take libSystem.R, which re-exports it with libunwind, libm, libdispatch
for l in libobjc.A libicucore.A; do
	python3 $R/tools/reef_patch.py rewrite $ROOT/usr/lib/$l.dylib $ROOT/usr/lib/$l.dylib.new --map /usr/lib/libSystem.B.dylib=/usr/lib/libSystem.R.dylib >/dev/null && mv $ROOT/usr/lib/$l.dylib.new $ROOT/usr/lib/$l.dylib
done
mkdir -p $ROOT/usr/local/bin $ROOT/tmp $ROOT/dev
for t in "$@"; do :; done
for f in $R/test/lab/t_*.c; do
	n=$(basename $f .c)
	$CC --target=x86_64-apple-macosx14.0 -nostdinc -isystem $($CC --print-resource-dir)/include -isystem $W/libcxx-cfg/avail -isystem $W/libcxx-cfg -isystem $W/dyld-sdk/usr/include -DXNU_PLATFORM_MacOSX -D_FORTIFY_SOURCE=0 -fno-stack-protector -w -c $f -o /tmp/$n.o || exit 1
	$LD -arch x86_64 -platform_version macos 14.0 14.0 -syslibroot $ROOT -e _main -o $ROOT/usr/local/bin/$n /tmp/$n.o -lSystem $ROOT/usr/lib/libSystem.R.dylib $ROOT/usr/lib/libobjc.R.dylib || exit 1
done
echo "root ready: $ROOT"
