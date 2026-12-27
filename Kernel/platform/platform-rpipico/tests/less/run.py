#!/usr/bin/env python3
"""Drive less with random keys on this computer. A model of it in here says
what must be on the screen after every key.

usage: run.py [seeds [steps]]"""
import os, pty, random, re, shutil, struct, subprocess, sys, tempfile, time
import fcntl, termios
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, '../vi'))
from run import Term, Vi, words
ROOT = os.path.join(HERE, '../../../../..')

def build(d):
    inc = os.path.join(d, 'inc'); os.mkdir(inc)
    for f in ('include/regexp.h', 'include/regmagic.h', 'libs/regexp.c'):
        shutil.copy(os.path.join(ROOT, 'Library', f), inc)
    exe = os.path.join(d, 'less')
    r = subprocess.run(['cc', '-w', '-g', '-O1', '-fsanitize=address,undefined', '-funsigned-char', '-D_GNU_SOURCE', '-Dsignal=sysv_signal', '-I' + inc,
        '-o', exe, os.path.join(HERE, '../../utils/less.c'), os.path.join(inc, 'regexp.c')], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr[-3000:])
    return exe

class Less(Vi):
    def __init__(s, argv, rows, cols, stdin=None):
        s.t = Term(rows, cols)
        pid, s.fd = pty.fork()
        if pid == 0:
            time.sleep(0.05)
            os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'
            if stdin: os.dup2(os.open(stdin, os.O_RDONLY), 0) if not stdin.startswith('|') else pipe_in(stdin[1:])
            os.execv(argv[0], argv)
        s.pid = pid
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        s.raw = ''
        s.idle(0.4)

def pipe_in(path):
    r, w = os.pipe()
    if os.fork() == 0:
        os.close(r)
        for c in iter(lambda f=open(path, 'rb'): f.read(700), b''):
            try: os.write(w, c)
            except OSError: break
        os._exit(0)
    os.close(w); os.dup2(r, 0)

def makefile(r):
    t = ''
    for _ in range(r.choice([0, 1, 5, 30, 100, 300])):
        k = r.random()
        if k < .15: l = ''
        elif k < .5: l = '\t' * r.randint(0, 3) + words(r, r.randint(1, 5))
        elif k < .8: l = words(r, r.randint(5, 30))
        elif k < .85: l = 'x' * r.choice([19, 20, 21, 39, 40, 41, 63, 64, 65, 80, 128])
        elif k < .9: l = 'NAME _\bi_\bt b\bbo\bol\bld and o\b_ \x01 \x7f end'
        elif k < .93: l = 'dos\r'
        else: l = words(r, r.randint(60, 250))
        t += l + '\n'
    if r.random() < .2: t = t[:-1]
    return t

def plain(l):
    if l.endswith('\r'): l = l[:-1]
    return re.sub('.\b(.)', r'\1', l.replace('o\b_', 'o'))

class Model:
    def __init__(s, text, rows, cols):
        s.lines = [plain(l) for l in text.split('\n')]
        if s.lines[-1] == '': s.lines.pop()
        s.h, s.c = rows - 1, cols
        s.num = s.chop = False; s.shift = 0; s.top = 0; s.pat = None; s.old = 0
        s.lay()
    def lay(s):
        w = s.c - (6 if s.num else 0)
        s.rows = []             # line number, first of its line?, text
        for n, l in enumerate(s.lines):
            x = ''; first = True; i = 0; skip = s.shift
            if s.chop:
                for c in l:
                    x += ' ' * (8 - len(x) % 8) if c == '\t' else '^' + chr(ord(c) ^ 64) if c < ' ' or c == '\x7f' else c
                s.rows.append((n, True, x[skip:skip + w])); continue
            while True:         # each row counts its tabs from its own start
                x = ''
                while i < len(l) and len(x) < w:
                    c = l[i]
                    if c == '\t': c = ' ' * (8 - len(x) % 8)
                    elif c < ' ' or c == '\x7f':
                        c = '^' + chr(ord(c) ^ 64)
                        if len(x) + 2 > w: break
                    x += c; i += 1
                s.rows.append((n, first, x[:w])); first = False
                if i >= len(l): break
    def screen(s):
        o = []
        for i in range(s.top, s.top + s.h):
            if i < len(s.rows):
                n, f, x = s.rows[i]
                o.append(((('%5d ' % (n + 1)) if f else ' ' * 6) if s.num else '') + x)
            else: o.append('~')
        return [x.ljust(s.c) for x in o]
    def down(s, n):
        s.top = max(s.top, min(s.top + n, len(s.rows) - s.h))
    def goline(s, n):
        for i, r in enumerate(s.rows):
            if r[0] == n and r[1]: s.jump(i); return
    def jump(s, i):
        if i != s.top: s.old = s.top; s.top = i
    def search(s, back, n):
        if s.pat is None: return
        l = s.rows[s.top][0] if s.rows else 0
        hits = [i for i in (range(l - 1, -1, -1) if back else range(l + 1, len(s.lines)))
                if re.search(s.pat, s.lines[i].replace('\r', ''))]
        if len(hits) >= n: s.goline(hits[n - 1])

def one(seed, steps, exe):
    r = random.Random(seed)
    rows, cols = r.choice([(24, 40), (32, 64), (12, 40), (40, 53), (8, 20), (26, 80), (50, 211), (60, 250)])
    text = makefile(r); m = Model(text, rows, cols); back = False
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'f'); open(p, 'w', newline='', encoding='latin-1').write(text)
        how = r.choice(['file', 'file', 'stdin', 'pipe'])
        v = Less([exe] + ([p] if how == 'file' else []), rows, cols, {'file': None, 'stdin': p, 'pipe': '|' + p}[how])
        done = []
        try:
            for _ in range(steps + 1):
                got = v.t.rows()[:-1]
                want = m.screen()
                if got != want:
                    return 'seed %d %dx%d %s: last keys %r\n%s\n%s' % (seed, cols, rows, how, done[-6:],
                        '\n'.join('%2d|%s|%s' % (i, a, '' if a == b else ' want |%s|' % b) for i, (a, b) in enumerate(zip(got, want))), v.t.rows()[-1] + v.raw[-900:] * ('rror' in v.raw))
                if r.random() < .06:
                    rows, cols = r.choice([x for x in [(24, 40), (12, 41), (8, 20), (26, 80), (60, 250)] if x != (rows, cols)])
                    v.t = Term(rows, cols); v.t.g = [['#'] * cols for _ in range(rows)]; done.append('%dx%d' % (cols, rows))
                    fcntl.ioctl(v.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0)); v.idle(.05)
                    at = m.rows[m.top] if m.rows else (0, True)
                    m.h, m.c, m.old = rows - 1, cols, None; m.lay()
                    if at[1] and m.rows: m.top = [i for i, x in enumerate(m.rows) if x[0] == at[0] and x[1]][0]
                    else: v.key('g'); m.top = 0
                    continue
                n = r.choice([0, 0, 0, 0, 1, 2, 3, 7, 50]); c = str(n) if n else ''
                k = r.random(); H = m.h
                if k < .3:
                    ks = c + r.choice(['j', '\r', '\x1bB', '\x1b[B', 'e']); m.down(n or 1)
                elif k < .45: ks = c + r.choice(['k', 'y', '\x1bA']); m.top = max(0, m.top - (n or 1))
                elif k < .52: ks = r.choice([' ', 'f', '\x06']); m.down(H)
                elif k < .59: ks = r.choice(['b', '\x02']); m.top = max(0, m.top - H)
                elif k < .63: ks = 'd'; m.down(H // 2)
                elif k < .67: ks = 'u'; m.top = max(0, m.top - H // 2)
                elif k < .70: ks = r.choice(['g', '\x1bH']); m.jump(0)
                elif k < .73: ks = r.choice(['G', '\x1bN']); m.jump(max(0, len(m.rows) - H))
                elif k < .78: n = r.randint(2, 200); ks = '%dg' % n; m.goline(n - 1)
                elif k < .84:
                    back = r.random() < .4; m.pat = r.choice(['ab', 'x$', '^$', 'bold', 'a.*z', 'zzzzzz', '[xy][ab]'])
                    ks = '?/'[not back] + m.pat + '\r'; m.search(back, 1)
                elif k < .89: ks = c + 'n'; m.search(back, n or 1)
                elif k < .91: ks = c + 'N'; m.search(not back, n or 1)
                elif k < .93 and m.old is not None: ks = "''"; m.jump(m.old)
                elif k < .95: ks = r.choice(['r', '=', 'h\x71', 'X', '-q'])
                elif k < .97 and len(m.lines):
                    ks = r.choice(['-N', '-S']); at = m.rows[m.top][0]
                    if ks == '-N': m.num = not m.num
                    else: m.chop = not m.chop; m.shift = 0
                    m.lay(); m.old = None       # that place may not start a row now
                    m.top = [i for i, x in enumerate(m.rows) if x[0] == at and x[1]][0]
                elif m.chop: ks = '\x1bC' if r.random() < .6 else '\x1bD'; m.shift = max(0, m.shift + (cols // 2 if ks[1] == 'C' else -(cols // 2))); m.lay()
                else: ks = '\x1bC'
                done.append(ks)
                if ks: v.key(ks)
        except Exception as x:
            return 'seed %d: %s %s\n%s' % (seed, type(x).__name__, x, v.raw[-1500:])
        finally:
            try: os.kill(v.pid, 9)
            except OSError: pass
            v.close()

if __name__ == '__main__':
    seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    steps = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    first = int(os.environ.get('FIRST', 1))
    with tempfile.TemporaryDirectory() as d:
        exe = build(d)
        with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 2)) as ex:
            out = list(ex.map(lambda s: one(s, steps, exe), range(first, first + seeds)))
    fails = [o for o in out if o]
    for f in fails[:3]: print(f)
    print('%d runs of %d keys, %d failed' % (seeds, steps, len(fails)))
    sys.exit(bool(fails))
