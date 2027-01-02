#!/usr/bin/env python3
"""The picture at the start: mksplash.py splash_data.h VERSION [PICTURE.png]

Own design. 320 by 320 in 16 colours. Each line of it: how often it comes, then pairs
of length and colour until it is full. The small letters are those of teletext, from
Bedstead (CC0). splash.c shows it. CMakeLists.txt runs this.
"""
import os, re, struct, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
N = 320
PAL = [(0, 0, 0), (255, 255, 255), (150, 160, 175), (70, 78, 95), (255, 225, 70), (255, 165, 40),
       (245, 85, 55), (215, 45, 120), (125, 60, 200), (38, 24, 66), (90, 210, 255)]
BLACK, WHITE, GREY, DARK, YELLOW, ORANGE, RED, PINK, VIOLET, SHADOW, BLUE = range(len(PAL))
BANDS = [YELLOW, YELLOW, ORANGE, ORANGE, RED, RED, PINK, PINK, VIOLET]
WORD = [("F", 25), ("U", 27), ("Z", 27), ("I", 9), ("X", 29)]
H, STROKE, GAP, TOP = 34, 8, 5, 34          # in dots of 2 by 2

def part_of(c, x, y, w):
    """Is this dot of the large letter c set?"""
    if c == "F":
        return x < STROKE or y < STROKE or (13 <= y < 12 + STROKE and x < w - 5)
    if c == "U":
        if y >= H - 3 and (x < y - H + 4 or x > w - 5 + H - y):
            return False
        return x < STROKE or x >= w - STROKE or y >= H - STROKE
    if c == "Z":
        q = (w - STROKE - 3) * (1 - (y - STROKE + 1) / (H - 2 * STROKE))
        return y < STROKE or y >= H - STROKE or q <= x < q + STROKE + 3
    if c == "X":
        q = (w - 10) * y / (H - 1)
        return q <= x < q + 10 or w - 10 - q <= x < w - q
    return True

def picture(version):
    a = [[BLACK] * N for _ in range(N)]
    def box(x, y, w, h, c):
        for r in a[y:y + h]:
            r[x:x + w] = [c] * w
    def text(x, y, s, c):
        for ch in s:
            for j, bits in enumerate(font[ord(ch) - 32]):
                for i in range(8):
                    if bits >> (7 - i) & 1:
                        a[y + j][x + i] = c
            x += 8
    def middle(y, s, c):
        text((N - 8 * len(s)) // 2, y, s, c)
    with open(HERE + "/../../../Applications/teletext/font.h") as f:
        font = [[int(v, 16) for v in re.findall("0x..", l)] for l in re.findall(r"^\t\{(0x.*)\}", f.read(), re.M)[:96]]
    for off, shadow in ((2, True), (0, False)):
        x = (N // 2 - sum(w for _, w in WORD) - GAP * 4) // 2
        for c, w in WORD:
            for j in range(H):
                for i in range(w):
                    if part_of(c, i, j, w):
                        box(2 * (x + i + off), 2 * (TOP + j + off), 2, 2, SHADOW if shadow else BANDS[j * 9 // H])
            x += w + GAP
    middle(156, "a small Unix for the PicoCalc", GREY)
    box(60, 184, 200, 1, DARK)
    box(84, 219, 24, 13, BLUE)
    text(88, 222, "F2", BLACK)
    text(118, 222, "start without rc", WHITE)
    middle(296, version, DARK)
    return a

def pack(a):
    out, y = [], 0
    while y < N:
        n = 1
        while y + n < N and n < 255 and a[y + n] == a[y]:
            n += 1
        out.append(n)
        x = 0
        while x < N:
            k = 1
            while x + k < N and k < 255 and a[y][x + k] == a[y][x]:
                k += 1
            out += [k, a[y][x]]
            x += k
        y += n
    return out

def png(name, a):
    rows = b"".join(b"\0" + b"".join(bytes(PAL[c]) for c in r) for r in a)
    part = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    with open(name, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 2, 0, 0, 0))
                + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))

a = picture(sys.argv[2])
d = pack(a)
with open(sys.argv[1], "w") as f:
    f.write("/* Made by mksplash.py */\nstatic const uint8_t splash_colours[][3] = {\n")
    f.writelines("\t{%d, %d, %d},\n" % c for c in PAL)
    f.write("};\nstatic const uint8_t splash_data[] = {\n")
    f.writelines("\t" + ", ".join(map(str, d[i:i + 24])) + ",\n" for i in range(0, len(d), 24))
    f.write("};\n")
if len(sys.argv) > 3:
    png(sys.argv[3], a)
