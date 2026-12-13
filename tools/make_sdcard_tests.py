#!/usr/bin/env python3
#
# Generate the FAT16 test cases for the emulator's SD card into a folder,
# one file or directory per case (see the README.txt it writes).
# tools/make_sdcard.sh runs it and puts the result on the card as SD0:/test.
#
#   tools/make_sdcard_tests.py <folder>

import os
import sys

README = '''FAT16 test cases, one file or directory per case:

empty.txt              0 bytes
sector.bin             exactly 512 bytes, bytes 0..255 twice
sector-plus-one.txt    513 bytes: the last byte is alone in the next sector
large.txt              102500 bytes, 2500 numbered lines: several clusters
many/                  40 entries with long names: spans sectors and clusters
deep/one/two/three/four/deep.txt   five directories down
empty/                 an empty directory
UPPER.TXT              8.3 name only
lower.txt              long name, lower case
Mixed Case With Spaces.txt         long name with spaces
a name that is much longer ...     long name over 63 characters: shown by its 8.3 name
raksmorgas.txt (with a ring and umlauts)   not ASCII: shown by its 8.3 name
hidden.txt             the hidden attribute (set by tools/make_sdcard.sh): not listed by ls
'''


def write(folder, name, data):
    path = os.path.join(folder, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as file:
        file.write(data)


def main():
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    write(folder, 'README.txt', README.encode('ascii'))
    write(folder, 'empty.txt', b'')
    write(folder, 'sector.bin', bytes(i & 0xFF for i in range(512)))
    write(folder, 'sector-plus-one.txt', (b'x' * 511 + b'\n') + b'!')
    # Numbered lines, so a missing or repeated piece shows
    write(folder, 'large.txt', b''.join(b'Line %05d of the large test file.......\n' % n for n in range(1, 2501)))
    for n in range(1, 41):
        write(folder, 'many/entry number %02d.txt' % n, b'This is entry %d\n' % n)
    write(folder, 'deep/one/two/three/four/deep.txt', b'Five directories down\n')
    os.makedirs(os.path.join(folder, 'empty'), exist_ok=True)
    write(folder, 'UPPER.TXT', b'An 8.3 name in upper case: no long name entry\n')
    write(folder, 'lower.txt', b'A lower case name: stored as a long name\n')
    write(folder, 'Mixed Case With Spaces.txt', b'A long name with spaces and mixed case\n')
    write(folder, 'a name that is much longer than sixty-three characters, so the 8.3 name is used.txt',
          b'The long name does not fit in FILE_NAME_SIZE: listed by its 8.3 name\n')
    write(folder, 'räksmörgås.txt', b'Not ASCII: listed by its 8.3 name\n')
    write(folder, 'hidden.txt', b'Hidden: ls does not list this file, but it can be opened\n')


if __name__ == '__main__':
    main()
