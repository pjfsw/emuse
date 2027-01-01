#!/usr/bin/env python3
"""
Make jofmodorese/apps/view/cells.c: how view shows each color as a character.

A character cell mixes two colors: the background, and as much of the text
color as the character covers. For each of 4096 colors this finds the mix
that is closest, out of all pairs of the 16 colors and the characters below.
That takes a PC some seconds, and a 68000 far too long.

The colors and the font are those of the graphics card. Run it again from the
repository root, if they change:

  tools/make_view_cells.py
"""

import re

PALETTE = 'jofmodorese/drivers/vga/vga_card.asm'
FONT = 'jofmodorese/fonts/font6x10.i'
OUTPUT = 'jofmodorese/apps/view/cells.c'

CHARACTERS = ' .:o#'        # From nothing to as much as there is, in the font above
LEVELS = 16                 # Of red, green and blue in the table
CONTRAST_COST = 0.25        # Higher avoids mixing colors that are far apart: less accurate, but calmer

# Colors are mixed as light, not as the numbers in a picture: those are close
# to the square root of it. 0-255 becomes 0-1016, which view calculates as well
def light(value):
    return value * value / 64


def read_palette():
    text = open(PALETTE).read()
    entries = re.findall(r'\$([0-9a-fA-F]{3})', text[text.index('\npalette:'):])[:16]
    # $0RGB, 3 bits for each
    return [[light((int(digit, 16) & 7) * 255 / 7) for digit in entry] for entry in entries]


def read_coverage():
    lines = [line for line in open(FONT) if 'dc.b' in line]
    coverage = []
    for character in CHARACTERS:
        rows = re.findall(r'\$(\w\w)', lines[ord(character) - 32].split(';')[0])
        coverage.append(sum(bin(int(row, 16)).count('1') for row in rows) / (6 * 10))
    return coverage


def make_mixes(palette, coverage):
    """All there is to choose from: color and character, the light of them together, and their cost"""
    mixes = []
    for background in range(16):
        for foreground in range(16):
            for i, part in enumerate(coverage):
                if (i == 0) != (foreground == background):
                    continue            # A space has no text color: one of them is enough
                b, f = palette[background], palette[foreground]
                contrast = sum((f[k] - b[k]) ** 2 for k in range(3))
                mixes.append(((background << 12) | (foreground << 8) | i,
                              *(b[k] + (f[k] - b[k]) * part for k in range(3)),
                              CONTRAST_COST * part * (1 - part) * contrast))
    return mixes


def main():
    palette = read_palette()
    coverage = read_coverage()
    mixes = make_mixes(palette, coverage)
    # The levels are even steps in the numbers of a picture: more of them for dark colors, as the eye has
    middle = [light((level + 0.5) * 256 / LEVELS) for level in range(LEVELS)]
    cells = []
    for red in middle:
        for green in middle:
            for blue in middle:
                cells.append(min(mixes, key=lambda mix: (mix[1] - red) ** 2 + (mix[2] - green) ** 2 +
                                                        (mix[3] - blue) ** 2 + mix[4])[0])

    with open(OUTPUT, 'w') as file:
        file.write('// Made by tools/make_view_cells.py: do not change it here\n\n#include "cells.h"\n\n')
        file.write(f'const char cell_characters[] = "{CHARACTERS}";\n\n')
        file.write('const uint8_t cell_coverage[] = { %s };\n\n' % ', '.join(str(round(part * 64)) for part in coverage))
        file.write('const int16_t color_light[16][3] = {\n')
        for color in palette:
            file.write('    { %s },\n' % ', '.join(str(round(part)) for part in color))
        file.write('};\n\nconst uint16_t cells[CELL_LEVELS * CELL_LEVELS * CELL_LEVELS] = {\n')
        for i in range(0, len(cells), 16):
            file.write('    %s,\n' % ', '.join('0x%04x' % cell for cell in cells[i:i + 16]))
        file.write('};\n')


if __name__ == '__main__':
    main()
