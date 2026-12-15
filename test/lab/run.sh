#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Run PROGRAM (a path inside ROOT) in a chroot of ROOT with kern.darwinator.use_cache=0, as the no-Mac libsystem test does:
# the sysctl is restored right after, whatever happens, and a lock keeps two of our runs apart.  Only our own files are in ROOT.
#   sh test/lab/run.sh ROOT TIMEOUT /usr/local/bin/prog args...
ROOT=$1; T=$2; shift 2
n=0; until mkdir /tmp/reef-fw.lock 2>/dev/null; do n=$((n+1)); [ $n -gt 60 ] && { echo 'run.sh: lock busy'; exit 99; }; sleep 1; done
mounted=; mount | grep -q " $ROOT/dev " || { mount -t devfs devfs $ROOT/dev && mounted=1; }
old=$(sysctl -n kern.darwinator.use_cache); oldd=$(sysctl -n kern.darwinator.dyld)
restore() { rmdir /tmp/reef-fw.lock; sysctl kern.darwinator.use_cache=$old kern.darwinator.dyld=$oldd >/dev/null; [ -z "$mounted" ] || umount $ROOT/dev; }
trap restore EXIT INT TERM
sysctl kern.darwinator.dyld=1 kern.darwinator.use_cache=0 >/dev/null
timeout $T chroot $ROOT "$@"; st=$?
echo "status $st"; exit $st
