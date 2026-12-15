#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Host-independent checks (CI on Linux, no Mach-O execution): build the shims, check their exports, unpack the Reef package,
# apply the patch tool to the whole tree and check that no Mach-O file still points at Reef's libSystem or libobjc.
#   sh test/check.sh [WORKDIR]      needs clang, ld64.lld, llvm-nm, python3, ar, tar, xz
R=$(cd "$(dirname "$0")/.." && pwd); W=${WORK:-${1:-$R/build}}
export PATH=$PATH:/usr/lib/llvm-18/bin:/usr/lib/llvm-19/bin:/usr/lib/llvm-20/bin:/usr/local/llvm21/bin
NM=${NM:-llvm-nm}; fail=0; ok() { echo "ok   $*"; }; bad() { echo "FAIL $*"; fail=1; }
rm -rf $W; mkdir -p $W
make -C $R/shim OUT=$W/shim >/dev/null || { echo "FAIL shim build"; exit 1; }
want="epoll_create1 epoll_ctl epoll_wait eventfd eventfd_write ppoll timerfd_create timerfd_settime reef_host reef_host_symbol reef_report_unsupported reef_allocate_low __reef_loader_path __reef_launch_items __reef_opened_as_application"
have=$($NM -g --defined-only $W/shim/usr/lib/libSystem.R.dylib | awk '{print $3}' | sed 's/^_//')
n=0; for s in $want; do echo "$have" | grep -qx -- "$s" || bad "libSystem.R misses $s"; n=$((n+1)); done; ok "libSystem.R exports the $n names"
for s in __reefTraceRetainsOf __reefTraceRetainsOfPrefix; do $NM -g --defined-only $W/shim/usr/lib/libobjc.R.dylib | grep -q " $s\$" || bad "libobjc.R misses $s"; done; ok "libobjc.R exports the 2 hooks"
sh $R/tools/extract.sh $W/reef >/dev/null || { echo "FAIL extract"; exit 1; }
ok "package unpacked, sha256 checked"
python3 $R/tools/reef_patch.py tree $W/reef $W/patched | tail -1
python3 - "$R" "$W/patched" <<'PY' || fail=1
import os, sys, struct
sys.path.insert(0, os.path.join(sys.argv[1], 'tools'))
import reef_patch as rp
old = ('/usr/lib/libSystem.B.dylib', '/usr/lib/libobjc.A.dylib')
files = left = newref = 0
for root, _, names in os.walk(sys.argv[2]):
    for n in names:
        p = os.path.join(root, n)
        if os.path.islink(p): continue
        d = open(p, 'rb').read()
        if not rp.is_macho(d): continue
        files += 1
        for name, c in rp.deps(bytearray(d)):
            if name in old: left += 1
            if name in rp.PRESET.values(): newref += 1
print('%d Mach-O files, %d references to the shims, %d left on Reef libSystem/libobjc' % (files, newref, left))
sys.exit(1 if left or not files or not newref else 0)
PY
[ $? = 0 ] && ok "tree patched" || bad "tree patch"
[ ! -e $W/patched/usr/lib/libSystem.B.dylib ] && ok "Reef libSystem and libobjc dropped" || bad "libSystem.B left in the tree"
[ $fail = 0 ] && echo "all ok"; exit $fail
