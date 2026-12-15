#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Unpack upstream/reef/cutefish-reef-*.deb (after checking its sha256) into DEST/ : the tree of /usr/lib/cutefish-reef
# (System/Library/Frameworks, usr/lib, host, ...).  The licence texts go to DEST/../doc.  Needs ar, tar, xz, sha256sum (or shasum).
#   sh tools/extract.sh DEST
R=$(cd "$(dirname "$0")/.." && pwd); DEST=$1
[ -n "$DEST" ] || { echo "usage: $0 DEST"; exit 1; }
DEB=$(ls $R/upstream/reef/cutefish-reef-*.deb | head -1)
want=$(awk "{print \$1}" $R/upstream/reef/SHA256SUM 2>/dev/null)
got=$(sha256sum "$DEB" 2>/dev/null || shasum -a 256 "$DEB"); got=${got%% *}
[ "$got" = "$want" ] || { echo "extract: sha256 of $DEB is $got, expected $want"; exit 1; }
T=$(mktemp -d); trap 'rm -rf $T' EXIT
(cd $T && ar x "$DEB" && tar xJf data.tar.xz ./usr/lib/cutefish-reef ./usr/share/doc/cutefish-reef) || exit 1
mkdir -p "$DEST" && cp -R $T/usr/lib/cutefish-reef/. "$DEST"/ && mkdir -p "$DEST/../doc" && cp -R $T/usr/share/doc/cutefish-reef/. "$DEST/../doc"/
echo "extracted $(basename $DEB) to $DEST"
