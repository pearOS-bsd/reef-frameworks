#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# The tests of a lab root, as root with darwinator.ko loaded:  sh test/lab/check-root.sh ROOT OUTDIR REPO
# Foundation (cases 1..15), the run loop, epoll, and an NSWindow with an NSTextField on a private window server (screenshot in OUTDIR/ui/shot.ppm).
ROOT=$1; O=$2; R=$3; fail=0
mkdir -p $O
fn=0
for i in 1 2 3 4 5 6 7 8 10 11 12 13 14 15; do
	if sh $R/test/lab/run.sh $ROOT 60 /usr/local/bin/t_foundation $i > $O/foundation-$i.log 2>&1; then fn=$((fn+1)); else echo "FAIL foundation case $i"; tail -3 $O/foundation-$i.log; fail=1; fi
done
echo "Foundation: $fn of 14 cases"
for t in t_epoll t_runloop; do sh $R/test/lab/run.sh $ROOT 60 /usr/local/bin/$t > $O/$t.log 2>&1 && echo "ok $t" || { echo "FAIL $t"; tail -5 $O/$t.log; fail=1; }; done
# a private window server: the binary of WindowServer's build in the tree of the libsystem work (nomac/full) is not here, so it is built from the repository
(cd $ROOT/../src/WindowServer && gmake WindowServer wsshot wswins wsclick wskey wsmove >/dev/null 2>&1) || { echo "FAIL window server build"; fail=1; }
cp $ROOT/../src/WindowServer/WindowServer $O/rfwsd; for t in wsshot wswins wsclick wskey wsmove; do cp $ROOT/../src/WindowServer/$t $O/; done
sh $R/test/lab/ws-run.sh $ROOT $O/ui 4 $O/rfwsd $O /usr/local/bin/t_appkit 4 9 > $O/ui.log 2>&1
cat $O/ui.log | tail -8
grep -q "bounds" $O/ui/windows.txt || { echo "FAIL: no NSWindow on screen"; fail=1; }
# a label, a text field, a button and a check box; three clicks on the button must run its action three times
AFTER="wsmove 190 594; sleep 0.3; wsclick 190 594; sleep 0.4; wsclick 190 594; sleep 0.4; wsclick 190 594; sleep 0.4; wsclick 128 637; sleep 0.4; wsclick 200 548; sleep 0.4; wskey 4 34" \
	sh $R/test/lab/ws-run.sh $ROOT $O/demo 2 $O/rfwsd $O /usr/local/bin/t_demo 9 r > $O/demo.log 2>&1
grep -c "button action" $O/demo.log | grep -q "^3$" || { echo "FAIL: the button's action did not run 3 times"; tail -5 $O/demo.log; fail=1; }
chmod -R a+rX $O
[ $fail = 0 ] && echo "all ok"; exit $fail
