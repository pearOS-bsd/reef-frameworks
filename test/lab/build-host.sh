#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# The pearOS AppKit host (host/reef_host.c) as /usr/lib/reef-host/libreef-appkit-host.so.dylib in a lab root; the fonts of the system into /usr/share/fonts/reef.
#   sh test/lab/build-host.sh REPO WORK ROOT WINDOWSERVER_REPO SKYLIGHT_REPO     (libwsclient.dylib must be in ROOT/usr/local/lib: WindowServer's demo/build-macho.sh)
R=$1; W=$2; ROOT=$3; WS=$4; SL=$5
CC=${CC:-/usr/local/llvm21/bin/clang}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}
RES=$($CC --print-resource-dir)/include
mkdir -p $ROOT/usr/lib/reef-host $ROOT/usr/share/fonts/reef
$CC --target=x86_64-apple-macosx14.0 -O2 -nostdinc -isystem $RES -isystem $W/libcxx-cfg/avail -isystem $W/libcxx-cfg -isystem $W/dyld-sdk/usr/include -I$WS/include -I$SL/include -I$R/upstream/stb -I$R/host \
	-DXNU_PLATFORM_MacOSX -DWS_DARWIN_ON_BSD -D_FORTIFY_SOURCE=0 -fno-stack-protector -fvisibility=hidden -Wall -Wno-nullability-completeness -Wno-availability -Wno-unused-function -Wno-unused-variable \
	-c $R/host/reef_host.c -o /tmp/reef_host.o || exit 1
$LD -arch x86_64 -platform_version macos 14.0 14.0 -syslibroot $ROOT -dylib -install_name /usr/lib/reef-host/libreef-appkit-host.so.dylib -o $ROOT/usr/lib/reef-host/libreef-appkit-host.so.dylib \
	/tmp/reef_host.o $ROOT/usr/local/lib/libwsclient.dylib -lSystem $ROOT/usr/lib/libSystem.R.dylib || exit 1
for f in Inter-Regular.ttf Inter-Bold.ttf DejaVuSans.ttf DejaVuSans-Bold.ttf DejaVuSansMono.ttf DejaVuSansMono-Bold.ttf; do
	p=$(find /usr/local/share/fonts /usr/share/fonts -name $f 2>/dev/null | head -1)
	[ -n "$p" ] && cp "$p" $ROOT/usr/share/fonts/reef/ || echo "no font $f on this machine (text will not be drawn in that face)"
done
echo "built $ROOT/usr/lib/reef-host/libreef-appkit-host.so.dylib"
