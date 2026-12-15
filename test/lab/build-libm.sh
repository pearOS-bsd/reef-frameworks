#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause (our script; openlibm 0.8.7 is MIT / BSD / ISC / public domain: FreeBSD msun, OpenBSD libm, FreeBSD's fdlibm, Julia project)
# /usr/lib/system/libsystem_m.dylib for the lab root: every libm name that Reef's frameworks and libicucore bind (sin, pow, exp, fmod, the long double ones ...).
# Stopgap until our libsystem builds Apple's Libm.  The tests of openlibm (LGPL) are not used.   sh test/lab/build-libm.sh WORK ROOT
W=$1; ROOT=$2; [ -n "$ROOT" ] || { echo "usage: $0 WORK ROOT"; exit 1; }
R=$(cd "$(dirname "$0")" && pwd)
CC=${CC:-/usr/local/llvm21/bin/clang}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}; AR=${AR:-/usr/local/llvm21/bin/llvm-ar}
V=0.8.7; SUM=e328a1d59b94748b111e022bca6a9d2fc0481fb57d23c87d90f394b559d4f062
T=${TMPDIR:-/tmp}/openlibm.$$; mkdir -p $T $ROOT/usr/lib/system; cd $T || exit 1
[ -f ${OPENLIBM_TGZ:-/nonexistent} ] && cp $OPENLIBM_TGZ o.tgz || fetch -q -o o.tgz https://github.com/JuliaMath/openlibm/archive/refs/tags/v$V.tar.gz || curl -sL -o o.tgz https://github.com/JuliaMath/openlibm/archive/refs/tags/v$V.tar.gz
got=$(sha256 -q o.tgz 2>/dev/null || sha256sum o.tgz | cut -d' ' -f1); [ "$got" = "$SUM" ] || { echo "openlibm: bad sha256 $got"; exit 1; }
mkdir ol && tar xzf o.tgz -C ol --strip-components=1 && cd ol || exit 1
CCX="$CC --target=x86_64-apple-macosx14.0 -nostdinc -isystem $($CC --print-resource-dir)/include -isystem $W/libcxx-cfg/avail -isystem $W/libcxx-cfg -isystem $W/dyld-sdk/usr/include -DXNU_PLATFORM_MacOSX -D_FORTIFY_SOURCE=0 -DDYLD_EXCLAVEKIT_UNAVAILABLE= -DDYLD_DRIVERKIT_UNAVAILABLE="
gmake -j4 libopenlibm.a OS=Darwin ARCH=amd64 CC="$CCX" AR=$AR USECLANG=1 USEGCC=0 >/dev/null 2>$T/err || { tail -20 $T/err; exit 1; }
$CCX -O2 -fno-builtin -c $R/libm_apple.c -o $T/libm_apple.o || exit 1
$LD -arch x86_64 -platform_version macos 14.0 14.0 -syslibroot $ROOT -dylib -install_name /usr/lib/system/libsystem_m.dylib -compatibility_version 1.0.0 -current_version 3200.0.0 \
	-all_load -o $ROOT/usr/lib/system/libsystem_m.dylib $T/libm_apple.o libopenlibm.a -lSystem || exit 1
cd /; rm -rf $T; echo "built $ROOT/usr/lib/system/libsystem_m.dylib"
