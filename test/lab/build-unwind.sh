#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause (our script; libunwind is LLVM's, Apache-2.0 with LLVM exceptions, from the llvm tree of the libsystem work)
# /usr/lib/system/libunwind.dylib: the _Unwind_* functions that Apple's libSystem exports (libc++abi, libobjc and the Swift runtime import them).
# Stopgap: this belongs to libcxx/libsystem.   sh test/lab/build-unwind.sh WORK ROOT
W=$1; ROOT=$2; [ -n "$ROOT" ] || { echo "usage: $0 WORK ROOT"; exit 1; }
CC=${CC:-/usr/local/llvm21/bin/clang}; CXX=${CXX:-/usr/local/llvm21/bin/clang++}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}
U=$W/llvm-libcxx/libunwind; RES=$($CC --print-resource-dir)/include; T=$(mktemp -d); mkdir -p $ROOT/usr/lib/system
F="--target=x86_64-apple-macosx14.0 -nostdinc -isystem $RES -isystem $W/libcxx-cfg/avail -isystem $W/libcxx-cfg -isystem $W/dyld-sdk/usr/include -isystem $W/dyld/include -I$U/include -I$U/src -DXNU_PLATFORM_MacOSX -D_FORTIFY_SOURCE=0 -DDYLD_EXCLAVEKIT_UNAVAILABLE= -DDYLD_DRIVERKIT_UNAVAILABLE= -O2 -funwind-tables -fno-stack-protector -w -D_LIBUNWIND_IS_NATIVE_ONLY -DNDEBUG -D_LIBUNWIND_USE_DLADDR=0 -fvisibility=hidden"
for f in $U/src/libunwind.cpp; do
	$CXX $F -std=c++17 -nostdinc++ -fno-exceptions -fno-rtti -c $f -o $T/$(basename $f).o || exit 1
done
for f in $U/src/UnwindLevel1.c $U/src/UnwindLevel1-gcc-ext.c; do $CC $F -std=c11 -fexceptions -c $f -o $T/$(basename $f).o || exit 1; done
for f in $U/src/UnwindRegistersRestore.S $U/src/UnwindRegistersSave.S; do $CC $F -x assembler-with-cpp -c $f -o $T/$(basename $f).o || exit 1; done
$LD -arch x86_64 -platform_version macos 14.0 14.0 -syslibroot $ROOT -dylib -install_name /usr/lib/system/libunwind.dylib -compatibility_version 1.0.0 -current_version 1.0.0 \
	-exported_symbols_list /dev/stdin -o $ROOT/usr/lib/system/libunwind.dylib $T/*.o -lSystem <<'SYMS' || exit 1
__Unwind_*
___register_frame
___deregister_frame
_unw_*
SYMS
rm -rf $T; echo "built $ROOT/usr/lib/system/libunwind.dylib"
