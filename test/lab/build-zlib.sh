#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause (our script; zlib is under the zlib licence, fetched from its release)
# /usr/lib/libz.1.dylib for the Reef root: Reef's own libz.1 only forwards to a Linux libz.so through reef_host_symbol.
#   sh test/lab/build-zlib.sh WORK ROOT      WORK: dyld tree of libsystem/tools/build.sh (has sdk headers); ROOT: gets usr/lib/libz.1.dylib
W=$1; ROOT=$2; [ -n "$ROOT" ] || { echo "usage: $0 WORK ROOT"; exit 1; }
CC=${CC:-/usr/local/llvm21/bin/clang}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}
V=1.3.1; SUM=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
T=${TMPDIR:-/tmp}/zlib.$$; mkdir -p $T $ROOT/usr/lib; cd $T || exit 1
[ -f ${ZLIB_TGZ:-/nonexistent} ] && cp $ZLIB_TGZ zlib.tgz || fetch -q -o zlib.tgz https://github.com/madler/zlib/releases/download/v$V/zlib-$V.tar.gz || curl -sL -o zlib.tgz https://github.com/madler/zlib/releases/download/v$V/zlib-$V.tar.gz
got=$(sha256 -q zlib.tgz 2>/dev/null || sha256sum zlib.tgz | cut -d' ' -f1); [ "$got" = "$SUM" ] || { echo "zlib: bad sha256 $got"; exit 1; }
tar xzf zlib.tgz && cd zlib-$V || exit 1
RES=$($CC --print-resource-dir)/include
for f in adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback inffast inflate inftrees trees uncompr zutil; do
	$CC --target=x86_64-apple-macosx14.0 -nostdinc -isystem $RES -isystem $W/libcxx-cfg/avail -isystem $W/libcxx-cfg -isystem $W/dyld-sdk/usr/include -DXNU_PLATFORM_MacOSX -D_FORTIFY_SOURCE=0 -O2 -fno-stack-protector -D_LARGEFILE64_SOURCE=1 -DHAVE_HIDDEN -w -c $f.c -o $f.o || exit 1
done
$LD -arch x86_64 -platform_version macos 14.0 14.0 -syslibroot $ROOT -dylib -install_name /usr/lib/libz.1.dylib -compatibility_version 1.0.0 -current_version 1.3.1 \
	-o $ROOT/usr/lib/libz.1.dylib *.o -lSystem || exit 1
ln -sf libz.1.dylib $ROOT/usr/lib/libz.dylib
rm -rf $T; echo "built $ROOT/usr/lib/libz.1.dylib"
