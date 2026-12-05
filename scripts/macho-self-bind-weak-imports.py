#!/usr/bin/env python3
"""Bind a Mach-O image's weak flat-namespace imports to the image itself.

When the image has no LC_DYLD_CHAINED_FIXUPS (e.g. arm64 iOS 17 classic dyld opcodes),
exit cleanly with status 0 instead of failing the build.
"""
import struct
import sys

LC_DYLD_CHAINED_FIXUPS = 0x80000034
MH_MAGIC_64 = 0xfeedfacf
path = sys.argv[1]
data = bytearray(open(path, 'rb').read())
if struct.unpack_from('<I', data, 0)[0] != MH_MAGIC_64:
    sys.exit(path + ': not a thin 64-bit Mach-O image')
commands = struct.unpack_from('<I', data, 16)[0]
at, fixups = 32, None
for _ in range(commands):
    command, size = struct.unpack_from('<II', data, at)
    if command == LC_DYLD_CHAINED_FIXUPS:
        fixups = struct.unpack_from('<I', data, at + 8)[0]
    at += size
if fixups is None:
    print('%s: no chained fixups (skipped)' % path)
    sys.exit(0)
_, _, imports, _, count, form, _ = struct.unpack_from('<7I', data, fixups)
size, ordinal_bits = {1: (4, 8), 2: (8, 8), 3: (16, 16)}[form]
mask, flat = (1 << ordinal_bits) - 1, (1 << ordinal_bits) - 2
changed = 0
for index in range(count):
    where = fixups + imports + index * size
    word = struct.unpack_from('<I', data, where)[0]
    if word & mask == flat and word >> ordinal_bits & 1:
        struct.pack_into('<I', data, where, word & ~mask)
        changed += 1
open(path, 'wb').write(data)
print('%s: %d weak flat-namespace imports bound to the image' % (path, changed))
