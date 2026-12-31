# mkfont.py bedstead.c > font.h: the letters of the SAA5050 (English set) from Bedstead,
# https://github.com/textmodes/bedstead, public domain (CC0).
# 5 by 9 points, in the middle of 8
import re, sys
glyphs = {}
for m in re.finditer(r'\{\{([0-7, ]+)\},\s*(0x[0-9a-fA-F]+)', open(sys.argv[1], encoding='utf-8').read()):
    rows = [int(x, 8) for x in m[1].split(',')]
    glyphs.setdefault(int(m[2], 16), rows)
# The characters 23 24 40 5b 5c 5d 5e 5f 60 7b 7c 7d 7e by language, EN 300 706 table 36: the
# number of the first seven is the one in the page itself, Polish is ours
sets = ["£$@←½→↑#\u2014¼‖¾÷", "#$§ÄÖÜ^_°äöüß", "#¤ÉÄÖÅÜ_éäöåü", "£$é°ç→↑#ùàòèì",
        "éïàëêùî#èâôûç", "ç$¡áéíóú¿üñèà", "#ůčťžýířéáěúš", "#ńąŻŚŁćóężśłź"]
def rows(c):
    g = glyphs.get(ord(c))
    if not g and c == 'Ś':      # not there: S lower by one, and the accent of C
        g = [glyphs[ord('Ć')][0]] + glyphs[ord('S')][:8]
    return '{%s}' % ', '.join('0x%02x' % (r << 2) for r in (g or sys.exit('no ' + c))[:9])
if __name__ == '__main__':
    print('/* Made by mkfont.py from Bedstead: public domain (CC0). 32 to 127, 9 rows each */')
    print('static const unsigned char font[96][9] = {')
    for c in range(32, 128):
        print('\t%s,' % rows(chr(c) if c < 127 else ' '))
    print('};\n\n/* English, German, Swedish, Italian, French, Spanish, Czech, Polish */')
    print('static const unsigned char national[8][13][9] = {')
    for t in sets:
        print('\t{' + ',\n\t '.join(rows(c) for c in t) + '},')
    print('};')
    print('\n/* The same as Unicode, for a terminal */')
    print('static const unsigned short national_code[8][13] = {')
    for t in sets:
        print('\t{' + ', '.join('0x%x' % ord(c) for c in t) + '},')
    print('};')
