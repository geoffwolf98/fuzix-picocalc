#!/usr/bin/env python3
"""Frotz on this computer, on a screen that is only pretended. Once with the whole story
in memory, and once with only three small pages of code and text: that has to look the
same. The stories come with Frotz: praxix by Andrew Plotkin and Dannii Willis, gntests by
Graham Nelson, strictz by Torbjorn Andersson. They are in the public domain or free to use."""
import concurrent.futures as cf
import fcntl, os, pty, random, re, select, struct, subprocess, sys, tempfile, termios, time

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.abspath(HERE + '/../../../../../Applications/frotz')
TMP = tempfile.TemporaryDirectory()
W = TMP.name
ENV = {**os.environ, 'HOME': '.', 'ASAN_OPTIONS': 'detect_leaks=0:exitcode=77', 'UBSAN_OPTIONS': 'halt_on_error=1:exitcode=77'}


class Screen:
    def __init__(s, rows, cols):
        s.rows, s.cols, s.y, s.x, s.rest = rows, cols, 0, 0, ''
        s.g = [[' '] * cols for _ in range(rows)]

    def blank(s, n):
        return [[' '] * s.cols for _ in range(n)]

    def line(s):
        if s.y == s.rows - 1:
            s.g = s.g[1:] + s.blank(1)
        else:
            s.y += 1

    def feed(s, t):
        s.rest += t
        while s.rest:
            c = s.rest[0]
            if c == '\x1b':
                m = re.match(r'\x1b\[([\d;]*)([A-Za-z])', s.rest)
                if not m:
                    return
                s.rest = s.rest[m.end():]
                p = [int(x or 0) for x in m[1].split(';')]
                n, k = p[0] or 1, m[2]
                if k == 'H':
                    s.y, s.x = min(n, s.rows) - 1, min((p + [1])[1] or 1, s.cols) - 1
                elif k == 'J':
                    s.g = s.blank(s.rows)
                elif k == 'K':
                    s.g[s.y][s.x:] = [' '] * (s.cols - s.x)
                elif k in 'ML':
                    n = min(n, s.rows - s.y)
                    if k == 'M':
                        s.g = s.g[:s.y] + s.g[s.y + n:] + s.blank(n)
                    else:
                        s.g = (s.g[:s.y] + s.blank(n) + s.g[s.y:])[:s.rows]
                elif k != 'm':
                    raise Exception('the PicoCalc does not know ESC [ ' + k)
                continue
            s.rest = s.rest[1:]
            if c == '\n':
                s.line()
            elif c == '\r':
                s.x = 0
            elif c >= ' ':
                if s.x >= s.cols:
                    s.x = 0
                    s.line()
                s.g[s.y][s.x] = c
                s.x += 1

    def text(s):
        return '\n'.join(''.join(l).rstrip() for l in s.g)


def play(exe, story, keys, opts=(), home=None, wait=.15, first=.6):
    """Returns the screens before each key and at the end, and how it ended (None: it did not)"""
    home = home or tempfile.mkdtemp(dir=W)
    m, sl = pty.openpty()
    fcntl.ioctl(sl, termios.TIOCSWINSZ, struct.pack('HHHH', 32, 64, 0, 0))
    p = subprocess.Popen([W + '/' + exe, *opts, story], stdin=sl, stdout=sl, stderr=sl, env=ENV, cwd=home, start_new_session=True)
    os.close(sl)
    scr, seen = Screen(32, 64), []

    def pump(w):
        end = time.time() + 2
        while time.time() < end and select.select([m], [], [], w)[0]:
            try:
                d = os.read(m, 65536)
            except OSError:
                break
            scr.feed(d.decode('latin1'))
    pump(first)
    for k in keys:
        seen.append(scr.text())
        if p.poll() is not None:
            break
        try:
            os.write(m, k.encode('latin1'))
        except OSError:
            break
        pump(wait)
    try:
        code = p.wait(.2)
    except subprocess.TimeoutExpired:
        code = None
    seen.append(scr.text())
    if code is None:
        p.kill()
        p.wait()
    os.close(m)
    return seen, code


def same(story, keys):
    a, b = play('all', story, keys), play('pages', story, keys)
    return len(a[0]) == len(keys) + 1 and a == b


def praxix():
    s, code = play('pages', HERE + '/praxix.z5', ['all\r'], ['-m'], wait=.8)
    return 'All tests passed.' in s[-1] and code is None


def story():
    """One with code behind the first 64 KB, in a routine that another one there called. It
    does m: set a mark, p: print it, s: save, r: restore"""
    buf, mark = 0x80, 0xF0
    w = lambda x: struct.pack('>H', x)

    def when(c, do):        # je g0 'c', or over it
        return bytes([0x41, 16, ord(c), 0x40 | len(do) + 2]) + do
    show = b'\xe6\xbf\x11'                            # print_num g1
    loop = b'\xe4\x0f' + w(buf) + w(0) + b'\xd0\x1f' + w(buf) + b'\x01\x10'       # sread, loadb -> g0
    loop += when('s', b'\xb5\x11' + show) + when('r', b'\xb6\x11' + show)
    loop += when('m', b'\xe2\x17' + w(mark) + b'\x00\x07') + when('p', b'\xd0\x1f' + w(mark) + b'\x00\x11' + show)
    loop += b'\xbb'
    loop += b'\x8c' + struct.pack('>h', -len(loop) - 1)
    d = bytearray(0x13000)
    d[0:16] = b'\x04\0' + w(1) + w(0x400) + w(0x400) + w(0x300) + w(0x300) + w(0x100) + w(0x300)
    d[18:24] = b'261227'
    d[26:28] = w(len(d) // 4)
    d[buf] = 60
    d[0x400:0x405] = b'\xe0\x3f' + w(0x12300 // 4) + b'\x11'
    d[0x12300:0x12306] = b'\0\xe0\x3f' + w(0x12400 // 4) + b'\x11'
    d[0x12400:0x12401 + len(loop)] = b'\0' + loop
    open(W + '/save.z4', 'wb').write(d)
    return W + '/save.z4'


def saving():
    f = story()
    for exe in 'all', 'pages':
        h = tempfile.mkdtemp(dir=W)
        q = h + '/frotz/one.qzl'
        end = lambda s: s[-1].rstrip().split('\n')
        s, code = play(exe, f, ['p\r', 'm\r', 's\r', 'one\r', 'p\r'], home=h)
        ok = 'File name [save.qzl]: one' in s[-1] and s[4].rstrip()[-1] == '1' and s[-1].rstrip()[-1] == '7'
        ok &= os.path.exists(q) and open(q, 'rb').read(4) == b'FORM' and s[1].rstrip().endswith('0')
        s, code = play(exe, f, ['s\r', 'one\r', 'n', 'p\r'], home=h)
        ok &= 'Replace it? (y/n) >n' in s[-1] and s[-1].rstrip()[-1] == '0'
        s, code = play(exe, f, ['p\r', 'r\r', 'one\r', 'p\r'], home=h)
        ok &= s[1].rstrip()[-1] == '0' and s[3].rstrip()[-1] == '2' and s[-1].rstrip()[-1] == '7'
        for opt in 'one', 'frotz/one.qzl':
            s, code = play(exe, f, ['p\r'], ['-L', opt], home=h)
            ok &= s[-1].rstrip()[-1] == '7'
        s, code = play(exe, HERE + '/gntests.z5', [], ['-L', 'one'], home=h)
        if not ok or code != 1:
            print(exe, code, s[-1])
            return False
    return True


def editing():
    """The line shown is the line that the game gets: Undo needs "all" to be typed right"""
    s, code = play('pages', HERE + '/praxix.z5', ['hel', '\x1b[D', '\x1b[D', 'x', '\x1b[C', '\x7f', '\x7f'])
    ok = s[-1].rstrip().split('\n')[-1] == '>hl'
    s, code = play('pages', HERE + '/praxix.z5', ['abc\r', 'def\r', '\x1b[A', '\x1b[A', '\x1b[B', '\x1b[A', '\x15'])
    last = [x.rstrip().split('\n')[-1] for x in s]
    return ok and last[3:7] == ['>def', '>abc', '>def', '>abc'] and last[7] == '>'


def timed():
    """A game that waits for a key for a while only"""
    s, code = play('pages', HERE + '/gntests.z5', [' ', '6', ' '], wait=1.5)
    return code is None and s[-1] != s[1]


def files():
    d = open(HERE + '/praxix.z5', 'rb').read()
    n = len(d)
    blorb = b'IFRS' + b'RIdx' + struct.pack('>I', 3) + b'abc\0' + b'ZCOD' + struct.pack('>I', n) + d + b'\0' * (n & 1)
    ok = True
    for name, data, good in [('a.zblorb', b'FORM' + struct.pack('>I', len(blorb)) + blorb, True), ('b.zblorb', b'FORM\0\0\0\0IFRSZCOE', False),
            ('c.zblorb', b'FORM\0\0\0\0IFRS' + b'ZCOE\xff\xff\xff\xff' * 9, False),
            ('d.z5', d[:5000], False), ('e.z5', d[:40], False), ('f.z5', b'', False), ('g.z5', b'hello' * 99, False), ('h.z5', None, False)]:
        if data is not None:
            open(W + '/' + name, 'wb').write(data)
        s, code = play('pages', W + '/' + name, ['all\r'], ['-m'], wait=.8 if good else .15)
        ok &= ('All tests passed.' in s[-1]) if good else code == 1 and 'frotz: ' in s[-1]
        if not ok:
            print(name, code, s[-1])
            return False
    return ok


def damaged(seed):
    """It may end or go round for ever, but only with a word about it"""
    r = random.Random(seed)
    d = bytearray(open(HERE + '/' + r.choice(['praxix.z5', 'gntests.z5', 'strictz.z5']), 'rb').read())
    for _ in range(r.choice([1, 3, 20])):
        d[r.choice([r.randrange(64), r.randrange(len(d)), r.randrange(len(d))])] = r.randrange(256)
    f = '%s/bad%d.z5' % (W, seed)
    open(f, 'wb').write(d)
    s, code = play('pages', f, ['y', 'all\r', ' ', '\r', '1'], ['-m', '-s', '1'], wait=.05, first=.15)
    if code not in (None, 0, 1):
        return s[-1]


def main():
    def build(name, flags):
        subprocess.run(['sh', '-c', 'gcc -g -O1 -fsanitize=address,undefined -fwrapv -w -Isrc %s src/*.c port/*.c -o %s/%s' % (flags, W, name)], check=True, cwd=SRC)
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 150
    first = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    with cf.ThreadPoolExecutor(8) as ex:
        list(ex.map(build, ['all', 'pages'], ['', '-DTEST_PAGES -DPAGES=3 -DPAGE_BITS=7']))
        t = {f.__name__: ex.submit(f) for f in (praxix, saving, editing, timed, files)}
        t['same screens'] = ex.submit(same, HERE + '/strictz.z5', ['n', '\r', ' '])
        t['same screens 2'] = ex.submit(same, HERE + '/gntests.z5', [' ', '1', ' ', '2', ' ', '4', ' ', '5', ' '])
        failed = [k for k, v in t.items() if not v.result()]
        bad = [(i, x) for i, x in enumerate(ex.map(damaged, range(first, first + n))) if x]
    for i, x in bad[:3]:
        print('damaged story', i, x)
    print('%d checks, failed: %s. %d damaged stories, %d failed' % (len(t), failed or 'none', n, len(bad)))
    return bool(failed or bad)


if __name__ == '__main__':
    sys.exit(main())
