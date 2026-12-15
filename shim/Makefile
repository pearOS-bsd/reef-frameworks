# SPDX-License-Identifier: BSD-2-Clause
# make [SYSROOT=dir with usr/lib/libSystem.B.dylib and libobjc.A.dylib (or the .tbd stubs of test/stub)] [OUT=dir]
# Builds OUT/usr/lib/libSystem.R.dylib and libobjc.R.dylib as x86_64 Mach-O (clang + ld64.lld, on FreeBSD or Linux).
CC = clang
LD64 ?= ld64.lld
SYSROOT ?= ../test/stub
OUT ?= ../build
# more libraries libSystem.R re-exports (Apple's libSystem.B re-exports libdispatch, libunwind ...; ours does not yet): paths under SYSROOT
EXTRA ?=
SYSLIB = $(firstword $(wildcard $(SYSROOT)/usr/lib/libSystem.B.dylib $(SYSROOT)/usr/lib/libSystem.B.tbd))
OBJCLIB = $(firstword $(wildcard $(SYSROOT)/usr/lib/libobjc.A.dylib $(SYSROOT)/usr/lib/libobjc.A.tbd))
TARGET = x86_64-apple-macosx14.0
CFLAGS = --target=$(TARGET) -ffreestanding -fno-stack-protector -fvisibility=hidden -O2 -Wall -Wno-unused-function
LDFLAGS = -arch x86_64 -platform_version macos 14.0 14.0 -syslibroot $(SYSROOT) -dylib

all: $(OUT)/usr/lib/libSystem.R.dylib $(OUT)/usr/lib/libobjc.R.dylib

$(OUT)/usr/lib/libSystem.R.dylib: libSystem.R.c gap.c linux_io.c
	mkdir -p $(OUT)/usr/lib $(OUT)/obj
	$(CC) $(CFLAGS) -c libSystem.R.c -o $(OUT)/obj/libSystem.R.o
	$(CC) $(CFLAGS) -c gap.c -o $(OUT)/obj/gap.o
	$(CC) $(CFLAGS) -c linux_io.c -o $(OUT)/obj/linux_io.o
	$(LD64) $(LDFLAGS) -install_name /usr/lib/libSystem.R.dylib -compatibility_version 1.0.0 -current_version 1.0.0 \
	  -reexport_library $(SYSLIB) $(foreach f,$(EXTRA),-reexport_library $(SYSROOT)/$(f)) $(OUT)/obj/libSystem.R.o $(OUT)/obj/gap.o $(OUT)/obj/linux_io.o -o $@

$(OUT)/usr/lib/libobjc.R.dylib: libobjc.R.c
	mkdir -p $(OUT)/usr/lib $(OUT)/obj
	$(CC) $(CFLAGS) -c libobjc.R.c -o $(OUT)/obj/libobjc.R.o
	$(LD64) $(LDFLAGS) -install_name /usr/lib/libobjc.R.dylib -compatibility_version 1.0.0 -current_version 1.0.0 \
	  -reexport_library $(OBJCLIB) $(OUT)/obj/libobjc.R.o $(SYSLIB) -o $@

clean:
	rm -rf $(OUT)
