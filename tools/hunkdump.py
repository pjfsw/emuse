#!/usr/bin/env python3
#
# Show the structure of an Amiga hunk file (.exe), as the kernel's loader
# reads it: the header with the hunk sizes, then each hunk with its type,
# size and relocations, and where each relocated pointer points.
#
#   tools/hunkdump.py <file.exe>

import struct
import sys

HUNK_NAMES = {
    0x3E9: 'CODE', 0x3EA: 'DATA', 0x3EB: 'BSS', 0x3EC: 'RELOC32',
    0x3F0: 'SYMBOL', 0x3F1: 'DEBUG', 0x3F2: 'END', 0x3F3: 'HEADER',
    0x3F7: 'DREL32',            # In an executable: the same as RELOC32SHORT (vasm -Fhunkexe writes it)
    0x3FC: 'RELOC32SHORT',
}
MEMORY_FLAGS = {0: 'any', 1: 'chip', 2: 'fast', 3: 'extended'}


class Reader:
    def __init__(self, data):
        self.data = data
        self.offset = 0

    def long(self):
        value, = struct.unpack_from('>I', self.data, self.offset)
        self.offset += 4
        return value

    def word(self):
        value, = struct.unpack_from('>H', self.data, self.offset)
        self.offset += 2
        return value

    def bytes(self, count):
        value = self.data[self.offset:self.offset + count]
        self.offset += count
        return value


def main():
    reader = Reader(open(sys.argv[1], 'rb').read())
    if reader.long() != 0x3F3:
        sys.exit('Not a hunk executable: no HUNK_HEADER')
    while reader.long() != 0:       # Resident library names: never used here
        sys.exit('Resident libraries are not supported')
    table_size = reader.long()
    first = reader.long()
    last = reader.long()
    sizes = []
    print('HEADER: %d hunks (%d to %d)' % (table_size, first, last))
    for index in range(last - first + 1):
        value = reader.long()
        size = (value & 0x3FFFFFFF) * 4
        sizes.append(size)
        print('  hunk %d: %d bytes, memory %s' % (index, size, MEMORY_FLAGS[value >> 30]))

    contents = {}                   # Hunk number -> its bytes, to show where pointers point
    hunk = -1
    while reader.offset < len(reader.data):
        kind = reader.long() & 0x3FFFFFFF
        name = HUNK_NAMES.get(kind, '0x%X' % kind)
        if kind in (0x3E9, 0x3EA):
            hunk += 1
            count = reader.long()
            contents[hunk] = bytearray(reader.bytes(count * 4)) + bytearray(sizes[hunk] - count * 4)
            print('%s hunk %d: %d bytes in the file, %d in memory' % (name, hunk, count * 4, sizes[hunk]))
        elif kind == 0x3EB:
            hunk += 1
            count = reader.long()
            contents[hunk] = bytearray(sizes[hunk])
            print('BSS hunk %d: %d bytes of zeros' % (hunk, count * 4))
        elif kind in (0x3EC, 0x3F7, 0x3FC):
            read = reader.long if kind == 0x3EC else reader.word
            while True:
                count = read()
                if count == 0:
                    break
                target = read()
                offsets = [read() for _ in range(count)]
                print('  %s: %d pointers to hunk %d' % (name, count, target))
                for offset in offsets:
                    value, = struct.unpack_from('>I', contents[hunk], offset)
                    pointed = bytes(contents.get(target, b'')[value:value + 24])
                    text = pointed.split(b'\0')[0].decode('latin-1') if pointed else ''
                    shown = ('  "%s"' % text) if (text.isprintable() and (len(text) >= 4)) else ''
                    print('    at %04X: hunk %d + %04X%s' % (offset, target, value, shown))
            if (kind != 0x3EC) and (reader.offset % 4):
                reader.offset += 2  # Padded to a long
        elif kind == 0x3F0:
            while True:
                count = reader.long()
                if count == 0:
                    break
                reader.bytes(count * 4 + 4)
            print('  SYMBOL (skipped)')
        elif kind == 0x3F1:
            reader.bytes(reader.long() * 4)
            print('  DEBUG (skipped)')
        elif kind == 0x3F2:
            print('  END')
        else:
            sys.exit('Unknown hunk type %s at offset %d' % (name, reader.offset - 4))


if __name__ == '__main__':
    main()
