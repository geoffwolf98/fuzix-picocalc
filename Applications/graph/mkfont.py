#!/usr/bin/env python3
"""Make font.h from the fonts of the PicoCalc's screen: 6x8, made bold for cells of 8x8, and
the small one for cells of 4x8. Run it here: python3 mkfont.py > font.h"""
import re
F = '../../Kernel/platform/platform-rpipico/fonts/'
a = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})\b', open(F + 'Font_8x6.h').read().split('F_6x8_LE')[1].split('};')[0].replace('Chr$', ''))]
b = b''.join(int(x, 16).to_bytes(4, 'little') for x in re.findall(r'0x([0-9A-Fa-f]{8})', open(F + 'smallfont.h').read()))


def glyph(f, c):
    w, h, first, n = f[:4]
    bits = ''.join('%08d' % int(bin(x)[2:]) for x in f[4:])
    p = (c - first) * w * h
    return [int(bits[p + y * w:p + y * w + w], 2) << (8 - w) for y in range(h)]


print('/* Made by mkfont.py from Font_8x6.h and smallfont.h of the kernel */')
print('static const unsigned char font8[96][8] = {')
for c in range(32, 128):
    g = [x | x >> 1 for x in glyph(a, c)] if c < 127 else [255] * 8
    print('\t{%s},\t/* %s */' % (','.join('%d' % x for x in g), chr(c) if c not in (92, 127) else 'x'))
print('};\nstatic const unsigned char font4[96][6] = {')
for c in range(32, 128):
    g = glyph(b, c) if c < 127 else [224] * 6
    print('\t{%s},' % ','.join('%d' % x for x in g))
print('};')
