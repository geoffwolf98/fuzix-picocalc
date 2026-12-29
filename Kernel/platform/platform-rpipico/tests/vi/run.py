#!/usr/bin/env python3
"""Drive vi with random keys on this computer, and check what it shows.

usage: run.py [seeds [steps [other-vi]]]

The terminal below understands only what vi sends. After every key:
 - drawing everything again must not change the screen
 - the screen must be the file, wrapped, starting at some line
Then the file is saved. With other-vi (an older build), the same keys must
give the same file."""
import os, pty, random, re, select, struct, subprocess, sys, tempfile, time
import fcntl, termios
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '../../../../../Applications/levee')
MODS = ('beep blockio display doscall editcor exec find flexcall gemcall globals '
        'insert main misc modify move rmxcall ucsd undo unixcall wildargs').split()

# SMALL=1: as if there were only room for a small screen
SMALL = ['-include', HERE + '/small.h'] if os.environ.get('SMALL') else []
SIZES = [(24, 40), (32, 64), (12, 40), (40, 53), (8, 20), (26, 80)]
LARGE = [(50, 200), (60, 250), (45, 160), (110, 60), (24, 80)]

def build(src, out):
    r = subprocess.run(['cc', '-w', '-g', '-O1', '-std=gnu89', '-fcommon', '-funsigned-char',
        '-fsanitize=address', '-DVT52=0', '-DANSI=1', '-DWINSIZE=1', '-DSIZE=12288' if out.endswith('old') else '-DGROW=%s' % os.environ.get('GROW', '8192'), '-o', out] + SMALL
        + [os.path.join(src, m + '.c') for m in MODS], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[-3000:])

class Term:
    def __init__(s, rows, cols):
        s.R, s.C = rows, cols
        s.B = rows              # the rows that scroll: vi uses only those
        s.g = [[' '] * cols for _ in range(rows)]
        s.y = s.x = 0
        s.buf = ''
        s.sent = 0
    def feed(s, data):
        s.sent += len(data)
        s.buf += data
        while s.buf:
            c = s.buf[0]
            if c == '\x1b':
                m = re.match(r'\x1b\[([\d;]*)([A-Za-z])', s.buf)
                if not m:
                    if len(s.buf) > 12: raise Exception('bad escape %r' % s.buf[:12])
                    return
                s.buf = s.buf[m.end():]
                n = [int(v or 0) for v in m.group(1).split(';')]
                k = m.group(2)
                if k == 'H': n = [max(v, 1) for v in n] + [1]; s.y, s.x = min(n[0], s.R) - 1, min(n[1], s.C) - 1
                elif k == 'K': s.g[s.y][s.x:] = [' '] * (s.C - s.x)      # nothing, past the end
                elif k == 'J': s.g[s.y][s.x:] = [' '] * (s.C - s.x); s.g[s.y + 1:] = [[' '] * s.C for _ in range(s.R - s.y - 1)]
                elif k == 'L': s.g.insert(s.y, [' '] * s.C); s.g.pop(s.B)
                elif k == 'M': s.g.pop(s.y); s.g.insert(s.B - 1, [' '] * s.C)
                elif k == 'm' and n in ([0], [7]): pass         # only how it looks
                elif k == 'r': s.B = n[1] if len(n) > 1 else s.R; s.y = s.x = 0
                else: raise Exception('escape %s' % k)
                continue
            s.buf = s.buf[1:]
            if c == '\n':
                if s.y == s.B - 1: s.g.pop(0); s.g.insert(s.B - 1, [' '] * s.C)
                else: s.y += 1
            elif c == '\r': s.x = 0
            elif c == '\a': pass
            elif c == '\b': s.x = max(0, s.x - 1)
            elif c >= ' ':
                if s.x == s.C:          # like the PicoCalc: wrap only now
                    s.x = 0
                    if s.y != s.B - 1: s.y += 1
                    else: s.g.pop(0); s.g.insert(s.B - 1, [' '] * s.C)
                s.g[s.y][s.x] = c
                s.x += 1
            else: raise Exception('control %r' % c)
    def rows(s): return [''.join(r) for r in s.g[:s.B]]

class Vi:
    def __init__(s, exe, path, rows, cols, args=()):
        s.t = Term(rows, cols)
        pid, s.fd = pty.fork()
        if pid == 0:
            time.sleep(0.05)
            os.chdir(os.path.dirname(path))
            os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'
            os.execv(exe, [exe, path] + list(args))
        s.pid = pid
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        s.raw = ''
        s.idle(0.6)
    def resize(s, rows, cols):
        s.t = Term(rows, cols)
        s.t.g = [['#'] * cols for _ in range(rows)]
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        s.key('\t')
    def asleep(s):
        try: return open('/proc/%d/stat' % s.pid).read().rsplit(')', 1)[1].split()[0] in 'SZ'
        except OSError: return True
    def save(s, path):
        s.key(':w! %s\r' % os.path.basename(path))
        end = time.time() + 5
        while not re.search(r'bytes?$|bytes? |write error', s.t.rows()[-1]):
            if time.time() > end: raise Exception('no answer to :w')
            s.idle()
        if 'error' in s.t.rows()[-1]: return ''     # an empty file
        return open(path, encoding='latin-1', newline='').read()
    def idle(s, first=0.0):
        end = time.time() + first
        quiet = 0
        while quiet < 3:
            r, _, _ = select.select([s.fd], [], [], 0.004)
            if r:
                try: d = os.read(s.fd, 65536).decode('latin-1')
                except OSError: return
                s.raw = (s.raw + d)[-6000:]
                s.t.feed(d); quiet = 0
            elif time.time() > end and s.asleep(): quiet += 1
    def key(s, k):
        os.write(s.fd, k.encode('latin-1'))
        # a lone Esc makes vi wait 0.1 s for the rest of a cursor key
        s.idle(0.13 if k.endswith('\x1b') else 0)
    def close(s):
        os.close(s.fd); return os.waitpid(s.pid, 0)[1]

def spread(line):
    out = ''
    for c in line:
        if c == '\t': out += ' ' * (8 - len(out) % 8)
        elif c < ' ' or c == '\x7f': out += '^' + chr(ord(c) ^ 64)
        else: out += c
    return out

def wrap(line, cols):
    out = spread(line)
    return [out[i:i + cols].ljust(cols) for i in range(0, max(len(out), 1), cols)]

def follows(rows, text, cols, cur, own):
    """does the screen show this text, from the start of some line?"""
    lines = text.split('\n')
    if lines[-1] == '': lines.pop()
    w = [wrap(l, cols) for l in lines]
    full = [l != '' and len(spread(l)) % cols == 0 for l in lines]
    # the cursor can be just past a row that is full: it has a row to itself
    past = own and cur[1] == 0 and cur[0] > 0 and rows[cur[0]].isspace()
    H = len(rows)
    for top in range(max(1, len(w))):
        if w and rows[0] != w[top][0] and len(w[top]) < H: continue
        flat = []
        for n, l in enumerate(w[top:]):
            if past and full[top + n] and (len(flat) + len(l) == cur[0]
                    or n == 0 and len(l) >= H and cur[0] == H - 1):
                l = l + [' ' * cols]
            if len(flat) + len(l) > H and flat:
                flat += ['@'.ljust(cols)] * (H - len(flat)); break
            flat += l
            if len(flat) >= H: break
        flat += ['~'.ljust(cols)] * (H - len(flat))
        for skip in range(0, max(0, len(flat) - H) + 1):
            if flat[skip:skip + H] == rows: return True
    return False

def words(r, n):
    return ' '.join(''.join(r.choice('abcdefgxyz(){}.;=') for _ in range(r.randint(1, 9))) for _ in range(n))

def makefile(r):
    t = ''
    for _ in range(r.randint(0, 60)):
        k = r.random()
        if k < .15: l = ''
        elif k < .6: l = '\t' * r.randint(0, 3) + words(r, r.randint(1, 5))
        elif k < .9: l = words(r, r.randint(8, 40))
        elif k < .95: l = 'x' * r.choice([39, 40, 41, 63, 64, 65, 80, 128])
        else: l = words(r, r.randint(100, 300))
        if len(t) + len(l) > 7000: break
        t += l + '\n'
    return t

def step(r):
    cnt = r.choice(['', '', '', '', '2', '3', '7'])
    k = r.random()
    if k < .45: return [cnt + r.choice(['h', 'j', 'k', 'l', 'j', 'k', 'w', 'b', 'e', '$', '^', '0', 'G', '\r', '-', 'H', 'L', 'M', '\x04', '\x15', '\x06', '\x02', '\x05', '\x19', '}', '{']).replace('0', '|' if cnt else '0')]
    if k < .53: return [r.choice(['\x1bA', '\x1bB', '\x1bC', '\x1bD', '\x1bH', '\x1b[A', '\x1b[B', '\x1bOC', '\x1bOD', '\x1b[H', '\x1b[F', '\x1b[5~', '\x1b[6~', '\x1b[1;5C'])]
    if k < .57: return ['z' + r.choice(['\r', '.', '-'])]
    if k < .61: return ['/' + r.choice('abcxyz') + r.choice(['', 'a']) + '\r']
    if k < .81:
        out = [r.choice(['i', 'a', 'A', 'I', 'o', 'O', 'cw', 'cc', 'C', 's', 'R'])]
        for _ in range(r.randint(0, 5)):
            out.append(r.choice([words(r, r.randint(1, 12)), 'q', '\t', '\r', '\x7f', '\x7f\x7f\x7f', '\x17', ' ']))
        return out + ['\x1b']
    if k < .95: return [r.choice([cnt + 'x', cnt + 'dd', 'dw', 'D', 'J', '~', 'p', 'P', 'yy', cnt + 'yw', 'u', 'rZ', '>>', '<<', '.', 'dG', 'd{'])]
    return [r.choice([':%s/a/bbbb/\r', ':3\r', ':1,3d\r', '\x07', ':set list\r:set nolist\r'])]

def one(seed, steps, exe, other):
    r = random.Random(seed)
    # an older vi can do only the small ones, and does not follow a changed window
    rows, cols = r.choice(SIZES if other else SIZES + LARGE)
    text = makefile(r)
    keys = [step(r) for _ in range(steps)]
    if other:       # these go by what fits on the screen, which has changed
        keys = [k for k in keys if k[0][-1] not in 'HLM\x02\x04\x05\x06\x15\x19' or len(k) > 1]
        keys = [k for k in keys if k != [':1,3d\r']]
    res = []
    with tempfile.TemporaryDirectory() as d:
        for n, e in enumerate([exe] + ([other] if other else [])):
            p = os.path.join(d, 'f%d' % n)
            open(p, 'w', newline='', encoding='latin-1').write(text)
            v = Vi(e, p, rows, cols)
            done = []
            def bad(why):
                scr = '\n'.join('%2d|%s|' % x for x in enumerate(v.t.rows()))
                return 'seed %d vi %d %dx%d: %s\nlast keys %r\ncursor %d,%d\n%s\n%s' % (seed, n, cols, rows, why, done[-8:], v.t.y, v.t.x, scr, v.raw[-300:] if 'Sanit' in v.raw else '')
            try:
                for ks in keys:
                    for k in ks:
                        done.append(k); v.key(k)
                        if ' [mo' in v.t.rows()[-1]: v.key('\r')
                    if not other and r.random() < .1:
                        rows, cols = r.choice([x for x in SIZES + LARGE if x != (rows, cols)]); done.append('%dx%d' % (cols, rows))
                        v.resize(rows, cols)
                    if n == 0:
                        a, c = v.t.rows()[:-1], (v.t.y, v.t.x)
                        v.key('\t')
                        b = v.t.rows()[:-1]
                        if a != b: return bad('drawn again it differs:\n' + '\n'.join('%2d|%s|' % (i, x) for i, x in enumerate(a) if x != b[i]))
                        if c != (v.t.y, v.t.x): return bad('cursor was at %s' % (c,))
                        now = v.save(p + 's')
                        scr = v.t.rows()[:-1]
                        if not follows(scr, now, cols, c, True) and not follows(scr, now, cols, c, False): return bad('not the file')
                    else:
                        v.key('\t'); now = v.save(p + 's')
                res.append(now)
            except Exception as x:
                if n == 1: return None      # the older one lost its way
                return bad('%s: %s' % (type(x).__name__, x))
            finally:
                try: os.kill(v.pid, 9)
                except OSError: pass
                v.close()
    if other and res[0] != res[1]: return 'seed %d %dx%d: the older vi made a different file' % (seed, cols, rows)
    return None

def backspace(exe):
    """Both codes for it, in the text, on the : line, and as a move the same as h"""
    a, b = backspaces(exe, 'h', 'h'), backspaces(exe, '\x7f', '\x08')
    return '' if a == b and a[:4] == 'adon' and 'Z' in a else 'backspace: %r, with h %r' % (b, a)

def backspaces(exe, one, two):
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'f'); open(p, 'w').write('one\n')
        v = Vi(exe, p, 24, 80)
        for k in ('i', 'abc', '\x7f', '\x08', 'd', '\x1b', 'A', 'xy', '\x1b', one, two, 'rZ',
                  ':', 'w! gZQ', '\x7f', '\x08', '\r'): v.key(k)
        time.sleep(0.3); v.idle()
        g = os.path.join(d, 'g')
        got = open(g).read() if os.path.exists(g) else sorted(os.listdir(d))
        os.kill(v.pid, 9); os.waitpid(v.pid, 0)
        return got

def linenumber(exe):
    """The number at the bottom follows the cursor while it is there, and paging shows it"""
    bad = []
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'f'); open(p, 'w').write(''.join('line %d\n' % (i + 1) for i in range(200)))
        v = Vi(exe, p, 24, 80)
        for k, shown in (('j', 0), ('\x06', 1), ('\x06', 1), ('\x02', 1), ('\x1b[6~', 1), ('5j', 1), ('k', 1), ('G', 1), ('100G', 1), ('\x04', 1), ('\x15', 1),
                ('x', 0), ('j', 0), ('\x06', 1), ('/line 7\r', 0), ('j', 0), ('\x07', 1), ('3k', 1), ('ix\x1b', 0), ('\x02', 1), ('1G', 1), ('\x02', 1)):
            v.key(k); v.idle(.05); g = v.t.rows(); m = re.search(r' line (\d+) -', g[-1])
            at = re.search(r'\d+', g[v.t.y]); at = at and at.group()
            if (m and m.group(1)) != (at if shown else None): bad.append('line number: after %r it says %r, cursor on %r' % (k, g[-1].strip(), g[v.t.y].strip()))
        os.kill(v.pid, 9); os.waitpid(v.pid, 0); os.close(v.fd)
    return '\n'.join(bad)

def pckeys(exe):
    """What a PC sends for a key does the same as the key of the PicoCalc, or the command"""
    text = ''.join('line %d of the text\n' % i for i in range(60))
    def go(keys):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 'f'); open(p, 'w').write(text)
            v = Vi(exe, p, 24, 80)
            for k in keys: v.key(k); v.idle(.05)
            at = (v.t.y, v.t.x); v.key('\x1b'); v.key(':w! %s\r' % (p + 's')); time.sleep(.2); v.idle()
            os.kill(v.pid, 9); os.waitpid(v.pid, 0); os.close(v.fd)
            return at, open(p + 's').read()
    e = '\x1b'
    same = [(e + 'A', e + '[A', e + 'OA', e + '[1;5A'), (e + 'B', e + '[B', e + 'OB'), (e + 'C', e + '[C', e + 'OC'), (e + 'D', e + '[D', e + 'OD'),
            (e + 'H', e + '[H', e + 'OH', e + '[1~', e + '[7~'), (e + 'N', e + '[F', e + 'OF', e + '[4~', e + '[8~'), (e + 'M', e + '[3~')]
    cases = []
    for before in (['3j', '5l'], ['3j', '5l', 'i', 'new']):
        for ks in same: cases += [(before + [ks[0], 'Z' if len(before) > 2 else 'iZ'], before + [k, 'Z' if len(before) > 2 else 'iZ']) for k in ks[1:]]
    cases += [(['\x06', 'iZ'], [e + '[6~', 'iZ']), (['\x06', '\x06', '\x02', 'iZ'], [e + '[6~', e + '[6~', e + '[5~', 'iZ'])]
    # keys that mean nothing, also in a prompt, and Esc with a command typed quickly behind it
    cases += [(['jiZ'], ['j', k, 'iZ']) for k in (e + '[15~', e + '[2~', e + '[Z', e + '[24;5~')]
    cases += [(['/9 of\r', 'iZ'], ['/9', e + '[A', ' of\r', 'iZ']), (['iab', e, 'Onew'], ['iab', e + 'Onew']), (['iab', e, 'O', '[x'], ['iab', e, 'O[x']), (['iab', e, 'jx'], ['iab' + e + 'jx'])]
    with ThreadPoolExecutor(8) as p: got = list(p.map(lambda c: (go(c[0]), go(c[1])), cases))
    return '\n'.join('PC key: %r is not as %r: %r %r' % (c[1], c[0], b[0], a[0]) for c, (a, b) in zip(cases, got) if a != b)

def files(exe):
    """Large files, more text than there was room for, a full disk, a file too large, another
    file in this one, places in the text, and several files. All at the same time"""
    big = ''.join('%d %s\n' % (i, 'some words ' * (i % 9)) for i in range(4000)) + 'z' * 50000 + '\n'
    half = big[:90000] + '\n'
    A, B = 'a' * 28 + '.1', 'a' * 28 + '.2'       # 30 characters, the longest name there is
    def go(keys, text='', others={}, args=()):
        """The files afterwards, the last line of the screen, and if vi still lives"""
        with tempfile.TemporaryDirectory() as d:
            for n, t in dict(others, f=text).items(): open(os.path.join(d, n), 'w').write(t)
            v = Vi(exe, os.path.join(d, 'f'), 24, 80, args)
            for k in keys: v.key(k); v.idle(.05)
            time.sleep(.2); v.idle(); s = v.t.rows()[-1]; alive = v.asleep() and 'Sanit' not in v.raw
            os.kill(v.pid, 9); os.waitpid(v.pid, 0); os.close(v.fd)
            return {n: open(os.path.join(d, n)).read() for n in dict(others, f=0)}, s, alive
    def ok(what, keys, text, want, others={}, says='', args=()):
        r = go(keys, text, others, args); want = dict(others, **(want if isinstance(want, dict) else {'f': want}))
        want.setdefault('f', text)
        if r[0] == want and r[2] and says in r[1]: return None
        return '%s: %s, %r' % (what, ', '.join('%s %r and not %r' % (n[-2:], r[0][n][:60], want[n][:60]) for n in want if r[0][n] != want[n]), r[1])
    AB = {A: 'A1\nA2\n', B: 'B1\nB2\n'}
    cases = [
        ('large', ['itop', '\x1b', 'G', 'Aq', '\x1b', ':w\r'], big, 'top' + big[:-1] + 'q\n'),
        ('copy', ['yG', 'P', ':w\r'], half, half[:-1] + half),    # G is at the end of the last line
        ('undo', ['dG', 'u', ':w\r'], big, big),
        ('in the middle', ['j', 'o'] + ['0123456789' * 40 + '\r'] * 60 + ['end', '\x1b', ':w\r'], 'one\ntwo\nthree\n' * 900,
            'one\ntwo\n' + ('0123456789' * 40 + '\n') * 60 + 'end\nthree\n' + 'one\ntwo\nthree\n' * 899),
        ('typed', ['i'] + ['0123456789' * 40 + '\r'] * 60 + ['\x1b', ':w\r'], '', ('0123456789' * 40 + '\n') * 60),
        ('full disk', ['x', ':w /dev/full\r'], 'one\n', 'one\n', {}, 'not saved'),
        ('too large', [':e huge\r', ':w!\r'], 'one\n', {}, {'huge': 'q' * 1500000}, 'part'),
        (':r', [':r ' + A + '\r', ':w\r'], 'one\ntwo\n', 'one\nA1\nA2\ntwo\n', AB),
        (':r at the end', ['G', ':r ' + A + '\r', ':w\r'], 'one\ntwo\n', 'one\ntwo\nA1\nA2\n', AB),
        (':r of none', [':r none\r', ':w\r'], 'one\n', 'one\n'),
        ('mark', ['j', 'ma', 'G', 'mb', '1G', "'a", 'x', "'b", 'x', ':w\r'], '1one\n2two\n3three\n4four\n', '1one\ntwo\n3three\nfour\n'),
        ('to a mark', ['j', 'ma', 'j', 'j', "d'a", ':w\r'], '1\n2\n3\n4\n5\n', '1\n5\n'),
        ('back to a mark', ['G', 'ma', '1G', "d'a", 'p', ':w\r'], '1\n2\n3\n', '1\n2\n3\n'),
        ('yank to a mark', ['ma', 'j', "y'a", 'G', 'p', ':w\r'], '1\n2\n3\n', '1\n2\n3\n1\n2\n'),
        ('undo to a mark', ['j', 'ma', 'j', "d'a", 'u', ':w\r'], '1\n2\n3\n4\n', '1\n2\n3\n4\n'),
        (':0r', ['G', ':0r ' + A + '\r', ':w\r'], 'one\ntwo\n', 'A1\nA2\none\ntwo\n', AB),
        (':1r', ['G', ':1r ' + A + '\r', ':w\r'], 'one\ntwo\n', 'one\nA1\nA2\ntwo\n', AB),
        (':$r', [':$r ' + A + '\r', ':w\r'], 'one\ntwo\n', 'one\ntwo\nA1\nA2\n', AB),
        (':r into nothing', [':r ' + A + '\r', ':w\r'], '', 'A1\nA2\n', AB),
        ('mark after a change', ['G', 'ma', '1G', 'dd', "'a", 'x', ':w\r'], '1one\n2two\n3three\n', '2two\nthree\n'),
        (':e', [':e ' + A + '\r', 'x', ':w\r', ':e ' + B + '\r', 'x', ':w\r'], 'one\n', {A: '1\nA2\n', B: '1\nB2\n'}, AB),
        (':n', ['x', ':w\r', ':n\r', 'x', ':w\r', ':n\r', 'x', ':w\r'], 'one\n', {'f': 'ne\n', A: '1\nA2\n', B: '1\nB2\n'}, AB, '', (A, B)),
    ]
    with ThreadPoolExecutor(len(cases)) as ex:
        return '\n'.join(b for b in ex.map(lambda c: ok(*c), cases) if b)

if __name__ == '__main__':
    seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 24
    steps = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    first = int(os.environ.get('FIRST', 1))
    with tempfile.TemporaryDirectory() as d:
        exe = os.path.join(d, 'vi'); build(SRC, exe)
        other = None
        if len(sys.argv) > 3: other = os.path.join(d, 'old'); build(sys.argv[3], other)
        with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 2)) as ex:
            out = list(ex.map(lambda s: one(s, steps, exe, other), range(first, first + seeds)))
        out.append(backspace(exe)); out.append(pckeys(exe)); out.append(files(exe)); out.append(linenumber(exe))
    fails = [o for o in out if o]
    for f in fails[:3]: print(f)
    print('%d runs of %d steps, %d failed' % (seeds, steps, len(fails)))
    sys.exit(bool(fails))
