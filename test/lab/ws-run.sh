#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Run a Mach-O program in a lab root against a private headless window server (its binary has another name: other agents pkill WindowServer) (software compositor, own socket inside the root), take a screenshot, list the windows.
#   sh test/lab/ws-run.sh ROOT OUTDIR SECONDS_BEFORE_SHOT WSD_BIN TOOLDIR /usr/local/bin/prog args...     (TOOLDIR: wsshot, wswins)
R=$1; O=$2; WAIT=$3; WS=$4; TD=$5; shift 5
mkdir -p $O $R/tmp $R/dev; rm -f $R/tmp/rfw.sock
n=0; until mkdir /tmp/reef-fw.lock 2>/dev/null; do n=$((n+1)); [ $n -gt 90 ] && { echo 'lock busy'; exit 99; }; sleep 1; done
mounted=; mount | grep -q " $R/dev " || { mount -t devfs devfs $R/dev && mounted=1; }
old=$(sysctl -n kern.darwinator.use_cache); oldd=$(sysctl -n kern.darwinator.dyld)
$WS -t -s $R/tmp/rfw.sock > $O/ws.log 2>&1 &
ws=$!
cleanup() { kill $app $ws 2>/dev/null; sysctl kern.darwinator.use_cache=$old kern.darwinator.dyld=$oldd >/dev/null; [ -z "$mounted" ] || umount $R/dev; rmdir /tmp/reef-fw.lock; }
trap cleanup EXIT INT TERM
sleep 2
sysctl kern.darwinator.dyld=1 kern.darwinator.use_cache=0 >/dev/null
WS_SOCKET=/tmp/rfw.sock chroot $R "$@" > $O/app.log 2>&1 &
app=$!
sleep $WAIT
export WS_SOCKET=$R/tmp/rfw.sock
PATH=$TD:$PATH
n=0; until $TD/wswins 2>/dev/null | grep -q bounds; do n=$((n+1)); [ $n -gt 40 ] && break; sleep 1; done; sleep 1
[ -z "$AFTER" ] || { sysctl kern.darwinator.dyld=1 kern.darwinator.use_cache=0 >/dev/null; eval "$AFTER"; sleep 2; }
$TD/wswins > $O/windows.txt 2>&1
$TD/wsshot $O/shot.ppm
sysctl kern.darwinator.use_cache=$old kern.darwinator.dyld=$oldd >/dev/null
kill $app 2>/dev/null; sleep 1
cat $O/app.log | tail -40; echo ---; cat $O/windows.txt
