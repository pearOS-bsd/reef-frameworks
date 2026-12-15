#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Rewrite the dylib load commands of Reef's Mach-O files so that they run on pearOS.

  reef_patch.py deps FILE                          list the dependencies of a thin x86_64 Mach-O file
  reef_patch.py rewrite IN OUT [--map OLD=NEW]...  rewrite install names in place (NEW must fit in the old command)
                                                   [--weak PATH]... make these dependencies weak and point them at a missing path
  reef_patch.py tree SRC DST [--drop REL]...       copy a Reef root and apply the pearOS preset to every Mach-O file

Preset (what `tree` and `--preset` apply):
  /usr/lib/libSystem.B.dylib -> /usr/lib/libSystem.R.dylib   (shim/libSystem.R.c: the 15 names only Reef's libSystem has)
  /usr/lib/libobjc.A.dylib   -> /usr/lib/libobjc.R.dylib     (shim/libobjc.R.c: 2 debugging hooks)
Both replacements have the same length as the original, so no load command grows.
Reef's own libSystem.B.dylib and libobjc.A.dylib are dropped by `tree` (--drop): ours take their place.
Only the load commands change; no code or data byte is touched."""
import os, shutil, struct, sys

MH64, FAT = 0xfeedfacf, 0xcafebabe
LC_ID_DYLIB, LC_LOAD_DYLIB, LC_LOAD_WEAK, LC_REEXPORT, LC_LAZY, LC_LOAD_UP = 0xd, 0xc, 0x80000018, 0x8000001f, 0x20, 0x80000023
DEP_CMDS = (LC_LOAD_DYLIB, LC_LOAD_WEAK, LC_REEXPORT, LC_LAZY, LC_LOAD_UP)
PRESET = {'/usr/lib/libSystem.B.dylib': '/usr/lib/libSystem.R.dylib', '/usr/lib/libobjc.A.dylib': '/usr/lib/libobjc.R.dylib'}
DROP = ('usr/lib/libSystem.B.dylib', 'usr/lib/libobjc.A.dylib')
MISSING = '/nonexistent/reef-missing.dylib'


def is_macho(data):
    return len(data) >= 32 and struct.unpack_from('<I', data, 0)[0] == MH64


def commands(data):
    """yield (offset, cmd, size, name or None) for every load command"""
    ncmds = struct.unpack_from('<I', data, 16)[0]
    p = 32
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', data, p)
        name = None
        if cmd in DEP_CMDS or cmd == LC_ID_DYLIB:
            off = struct.unpack_from('<I', data, p + 8)[0]
            name = bytes(data[p + off:data.index(0, p + off)]).decode()
        yield p, cmd, size, name
        p += size


def deps(data):
    return [(n, c) for _, c, _, n in commands(data) if n is not None and c != LC_ID_DYLIB]


def rewrite(data, maps, weak=(), preset=False):
    """returns the number of changed commands; edits data in place"""
    changed = 0
    m = dict(PRESET) if preset else {}
    m.update(maps)
    for p, cmd, size, name in list(commands(data)):
        if name is None or cmd == LC_ID_DYLIB:
            continue
        off = struct.unpack_from('<I', data, p + 8)[0]
        new = m.get(name)
        if name in weak:
            new = MISSING
            struct.pack_into('<I', data, p, LC_LOAD_WEAK)
        if new is None:
            continue
        nb = new.encode()
        if len(nb) + 1 > size - off:
            raise SystemExit('reef_patch: %s does not fit in the load command of %s' % (new, name))
        data[p + off:p + size] = nb + b'\0' * (size - off - len(nb))
        changed += 1
    return changed


def cmd_rewrite(argv):
    src, dst = argv[0], argv[1]
    maps, weak, preset = {}, [], False
    i = 2
    while i < len(argv):
        a = argv[i]
        if a == '--map':
            k, v = argv[i + 1].split('=', 1); maps[k] = v; i += 2
        elif a == '--weak':
            weak.append(argv[i + 1]); i += 2
        elif a == '--preset':
            preset = True; i += 1
        else:
            raise SystemExit('reef_patch: unknown option ' + a)
    data = bytearray(open(src, 'rb').read())
    if not is_macho(data):
        raise SystemExit('reef_patch: %s is not a thin 64 bit Mach-O file' % src)
    n = rewrite(data, maps, weak, preset)
    open(dst, 'wb').write(data)
    os.chmod(dst, os.stat(src).st_mode)
    print('%s: %d load commands changed' % (dst, n))


def cmd_tree(argv):
    src, dst = argv[0], argv[1]
    drop = list(DROP)
    i = 2
    while i < len(argv):
        if argv[i] == '--drop':
            drop.append(argv[i + 1]); i += 2
        else:
            raise SystemExit('reef_patch: unknown option ' + argv[i])
    if os.path.exists(dst):
        raise SystemExit('reef_patch: %s exists' % dst)
    shutil.copytree(src, dst, symlinks=True)
    for d in drop:
        p = os.path.join(dst, d)
        if os.path.lexists(p):
            os.remove(p)
    files = changed = 0
    for root, _, names in os.walk(dst):
        for n in names:
            p = os.path.join(root, n)
            if os.path.islink(p):
                continue
            with open(p, 'rb') as f:
                head = f.read(4)
            if len(head) < 4 or struct.unpack('<I', head)[0] != MH64:
                continue
            data = bytearray(open(p, 'rb').read())
            c = rewrite(data, {}, (), True)
            if c:
                open(p, 'wb').write(data)
                changed += c
            files += 1
    print('%s: %d Mach-O files, %d load commands changed' % (dst, files, changed))


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ('deps', 'rewrite', 'tree'):
        sys.exit(__doc__)
    if sys.argv[1] == 'deps':
        data = bytearray(open(sys.argv[2], 'rb').read())
        for n, c in deps(data):
            print('%s%s' % (n, ' (weak)' if c == LC_LOAD_WEAK else ' (reexport)' if c == LC_REEXPORT else ''))
    elif sys.argv[1] == 'rewrite':
        cmd_rewrite(sys.argv[2:])
    else:
        cmd_tree(sys.argv[2:])


if __name__ == '__main__':
    main()
