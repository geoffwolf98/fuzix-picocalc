#!/usr/bin/env python3
"""sort, cut and tr with random input and options, next to the ones of this computer.
usage: run.py [rounds [seed]]"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); U = H + '/../../../../../Applications/util/'
rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 1500; seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
ENV = dict(os.environ, LC_ALL='C', _POSIX2_VERSION='199209', ASAN_OPTIONS='detect_leaks=0')

def text(r, sep, end=True):
    kind = r.choice(['word', 'num', 'any', 'long', 'few'])
    def word():
        if kind == 'num': return r.choice(['', ' ', '-', ' -']) + str(r.randint(0, r.choice([9, 1000, 10**9]))) + r.choice(['', '.5', '.25', 'x', '.'])
        if kind == 'any': return ''.join(chr(r.choice([r.randint(1, 255), r.randint(32, 126)])) for _ in range(r.randint(0, 9))).replace('\n', '').replace('\x80', '')   # GNU sort -n skips 0x80 in numbers
        if kind == 'few': return r.choice('abAB')
        return ''.join(r.choice('abcXYZ01 .-_') for _ in range(r.randint(0, 700 if kind == 'long' else 8)))
    n = r.choice([0, 1, 2, 9, 60, r.randint(1, 700)]) if kind != 'long' else r.randint(0, 25)
    t = '\n'.join(sep.join(word() for _ in range(r.choice([1, 1, 2, 3, 5, 5, 90 if kind == 'few' else 4]))) for _ in range(n))
    return t + ('\n' if n and (end or r.random() < .8) else '')

def sort_case(r):
    o = [r.choice(['-', '-', '-r', '-n', '-u', '-f', '-b', '-d', '-i', '-rn', '-nu', '-fu', '-bf'])]; sep = r.choice(':\t ;')
    o = [x for x in o if x != '-']
    if r.random() < .5:
        if sep != ' ' or r.random() < .5: o.append('-t' + sep)
        a = r.randint(0, 3); m = r.choice(['', '', 'n', 'r', 'f', 'b'])
        o.append('+%d%s' % (a, m))
        if r.random() < .6: o.append('-%d%s' % (a + r.randint(0, 2), r.choice(['', '', '.0', '.1', '.3'])))
    for _ in range(r.choice([0, 0, 1, 1, 2, 3])):
        a = r.randint(1, 4); m = lambda: r.choice(['', '', '', 'n', 'r', 'f', 'b', 'nr', 'd', 'i', 'bf'])
        o.append('-k%d%s%s%s' % (a, r.choice(['', '', '.1', '.2', '.4']), m(), r.choice(['', ',%d%s%s' % (a + r.randint(0, 2), r.choice(['', '.0', '.1', '.3']), m())])))
    if r.random() < .15: o.append('-s')
    return 'sort', o, text(r, sep)

def cut_case(r):
    def lst():
        out = []
        for _ in range(r.randint(1, 4)):
            a = r.randint(1, 12); out.append(r.choice([str(a), '%d-%d' % (a, a + r.randint(0, 9)), '%d-' % a, '-%d' % a]))
        return ','.join(out)
    sep = r.choice(':\t ;')
    if r.random() < .5: return 'cut', [r.choice(['-c', '-b']) + lst()], text(r, sep, False)
    return 'cut', ['-f', lst()] + ([] if sep == '\t' else ['-d', sep]) + (['-s'] if r.random() < .3 else []), text(r, sep, False)

def tr_case(r):
    def st(n):
        s = ''
        while len(s) < n: s += r.choice([r.choice('abcxyz019 .:'), r.choice(['a-z', 'A-Z', '0-9', 'a-f', 'x-z']), r.choice(['\\n', '\\t', '\\\\', '\\101', '\\012', '[:alpha:]', '[:upper:]', '[:lower:]', '[:digit:]', '[:space:]', '[:punct:]', '[=', '[a'])])
        return s
    o = r.choice([[], [], ['-d'], ['-s'], ['-c'], ['-cd'], ['-cs'], ['-ds']]); one = st(r.randint(1, 6)); two = r.choice([st(r.randint(1, 6)), '_', '\\n', 'A-Z'])
    a = o + [one] + ([] if o in (['-d'], ['-cd']) or (o == ['-s'] and r.random() < .5) else [two])
    return 'tr', a, text(r, r.choice(': '), False)

def run(p, a, t, d):
    try: r = subprocess.run([p] + a, input=t.encode('latin-1'), capture_output=True, env=ENV, timeout=20, cwd=d)
    except subprocess.TimeoutExpired: return None, b'', b'hangs'
    return r.returncode, r.stdout, r.stderr

def one(a):
    n, d = a; r = random.Random(seed * 1000003 + n); p, o, t = r.choice([sort_case, cut_case, tr_case])(r)
    want = run(p, o, t, d)
    if want[0] != 0: return p, None
    got = run(d + '/' + p, o, t, d)
    if got[0] == 0 and got[1] == want[1]: return p, 0
    k = next((i for i, (x, y) in enumerate(zip(got[1] + b'\0', want[1] + b'\0')) if x != y), min(len(got[1]), len(want[1])))
    return p, 'round %d: %s %r, %d characters: ends with %s %r, at %d %r, not %r' % (n, p, o, len(t), got[0], got[2][:300], k, got[1][max(0, k - 20):k + 30], want[1][max(0, k - 20):k + 30])

with tempfile.TemporaryDirectory() as d:
    for p in ('sort', 'cut', 'tr'):
        c = subprocess.run(['cc', '-w', '-g', '-O1', '-funsigned-char', '-std=gnu89', '-fcommon', '-D_GNU_SOURCE', '-fsanitize=address,undefined', '-DLIMIT=3000', '-o', d + '/' + p, U + p + '.c'], capture_output=True, text=True)
        if c.returncode: sys.exit(c.stderr[-2000:])
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as ex: got = list(ex.map(one, ((n, d) for n in range(rounds))))
bad = [w for _, w in got if w]
for b in bad[:12]: print(b)
for p in ('sort', 'cut', 'tr'): print('%s: %d compared, %d other' % (p, sum(1 for q, w in got if q == p and w is not None), sum(1 for q, w in got if q == p and w)))
sys.exit(bool(bad))
