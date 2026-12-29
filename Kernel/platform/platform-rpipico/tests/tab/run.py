#!/usr/bin/env python3
"""Press Tab in the line editor of fsh, on this computer: names that must come
out, then random keys. usage: run.py [seeds]"""
import os, random, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, '../vi'))
import fcntl, pty, struct, termios, time
from concurrent.futures import ThreadPoolExecutor
from run import Term, Vi
ROOT = os.path.join(HERE, '../../../../..')

def build(d):
    inc = os.path.join(d, 'inc'); os.makedirs(inc + '/readline')
    shutil.copy(ROOT + '/Library/include/readline/readline.h', inc + '/readline')
    open(inc + '/syscalls.h', 'w').write('#include <stdint.h>\n#ifndef SC\n#define SC\n'
        'struct __dirent { uint16_t d_ino; char d_name[30]; };\nint _getdirent(int, void *, int);\n#endif\n')
    exe = d + '/tab'
    r = subprocess.run(['cc', '-w', '-g', '-O1', '-funsigned-char', '-fsanitize=address,undefined', '-D__arm__',
        '-I' + inc, '-o', exe, HERE + '/main.c', ROOT + '/Library/libs/readline.c',
        ROOT + '/Applications/V7/cmd/sh/complete.c'], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr[-3000:])
    return exe

class Shell(Vi):
    def __init__(s, exe, cwd, rows=24, cols=64):
        s.t = Term(rows, cols)
        pid, s.fd = pty.fork()
        if pid == 0:
            time.sleep(0.05)
            os.chdir(cwd)
            os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'
            os.environ['TESTPATH'] = '%s/bin::%s/bin2' % (cwd, cwd)
            os.execv(exe, [exe])
        s.pid = pid
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        s.raw = ''; s.idle(0.4)
    def key(s, k): os.write(s.fd, k.encode('latin-1')); s.idle()
    def line(s):
        """What the shell would get"""
        s.raw = ''; s.key('\n')
        a, b = s.raw.rfind('\n['), s.raw.rfind(']')
        if a == -1 or b < a: raise Exception('no line in %r' % s.raw)
        return s.raw[a + 2:b]

LONG = 'thirty_characters_in_the_name_'
FILES = ['alpha.txt', 'alphabet', 'beta', 'My File', 'My Files/x', "it's", 'dir/one', 'dir/two', 'dir/.hid', 'cost$', '.profile',
    LONG, 'dir/sub/deep', 'n^x', 'plain', 'a=b']
CASES = [   # typed, then what the line must be
    ('be\t', 'be'), ('l\t', 'less '), ('less al\t', 'less alpha'), ('less alp\t.\t', 'less alpha.txt '),
    ('less b\t', 'less b'), ('less be\t', 'less beta '), ('cat di\t', 'cat dir/'), ('cat dir/o\t', 'cat dir/one '),
    ('cat dir/s\td\t', 'cat dir/sub/deep '), ('cat dir/.\t', 'cat dir/.hid '), ('cat .p\t', 'cat .profile '),
    ('cat ..\t', 'cat ../'), ('cat My\t', 'cat My\\ File'), ('cat "My\t', 'cat "My File'), ("cat 'My Files\t", "cat 'My Files/"),
    ('cat "My Files/\t', 'cat "My Files/x" '), ('cat My\\ Files/\t', 'cat My\\ Files/x '),
    ('cat it\t', "cat it\\'s "), ("cat 'it\t", "cat 'it"), ('cat "it\t', 'cat "it\'s" '), ('cat co\t', 'cat cost\\$ '),
    ('cat "co\t', 'cat "cost\\$" '), ('cat n\t', 'cat n\\^x '), ('cat th\t', 'cat ' + LONG + ' '),
    ('exp\t', 'export '), ('ex\t', 'ex'), ('c\t', 'c'), ('cd di\t', 'cd dir/'), ('ls;le\t', 'ls;less '), ('ls | le\t', 'ls | less '),
    ('ls |le\t', 'ls |less '), ('if le\t', 'if less '), ('ls 2>&1 be\t', 'ls 2>&1 beta '), ('ls >be\t', 'ls >beta '), ('>be\t', '>beta '),
    ('>beta le\t', '>beta less '), ('dd if=be\t', 'dd if=beta '), ('X=be\t', 'X=beta '), ('X=1 le\t', 'X=1 less '),
    ('cat $HO\t', 'cat $HO'), ('cat *b\t', 'cat *b'), ('zzz\t', 'zzz'), ('cat nodir/a\t', 'cat nodir/a'), ('cat beta\t', 'cat beta '),
    ('./to\t', './tool '), ('to\t', 'tool '), ('pl\t', 'pl'), ('only\t', 'only2 '), ('cat \\\t', 'cat \\'),
    ('cat be x\x02\x02\t', 'cat beta x'), ('cat be\x02\x02\t', None), ('cat al\x01\t', None), ('cat bin/l\t', 'cat bin/less '),
]
def files(d):
    os.makedirs(d + '/bin'); os.makedirs(d + '/bin2')
    for f in FILES:
        os.makedirs(os.path.dirname(d + '/' + f), exist_ok=True); open(d + '/' + f, 'w').close()
    for f in ('bin/less', 'bin/cat', 'bin/cp', 'bin/bench', 'bin/beep', 'bin2/cat', 'bin2/only2', 'tool'):
        open(d + '/' + f, 'w').close(); os.chmod(d + '/' + f, 0o755)
    os.makedirs(d + '/many')
    for i in range(400): open(d + '/many/file%03d' % i, 'w').close()

def case(a):
    exe, cwd, (keys, want) = a
    s = Shell(exe, cwd)
    for k in keys.split('\t')[:-1]:
        s.key(k); s.key('\t')
    got = s.line(); s.close()
    return None if want is None or got == want else '%r gave %r, not %r' % (keys, got, want)

R = '\x12'
SEARCH = [  # after ls one, cat two, ls three, ls three, echo four: the keys, then the line
    (R + 'ls\n', 'ls three'), (R + 'ls' + R + '\n', 'ls one'), (R + 'ls' + R + R + '\n', 'ls one'),
    (R + 't' + '\n', 'ls three'), (R + 'two\n', 'cat two'), (R + 'lsx\n', 'ls three'), (R + 'zz\n', None),
    (R + 'two\x7f\x7f\x7fls\n', 'ls three'), (R + 'two\x1b[D3\n', 'cat tw3o'), (R + 'two\x013\n', '3cat two'),
    ('new' + R + 'two\x03!\n', 'new!'), ('new' + R + 'two\x07!\n', 'new!'), ('new\x02' + R + 'two\n', 'cat two'),
    ('new' + R + '\n', 'new'), ('new\x10\x10' + R + 'one\n', 'ls one'), (R + 'one' + '\x10\n', 'echo four'),
    # the keys of a PC, and page up and down of the PicoCalc, which do nothing here
    ('ab\x1b[5~c\x1b[6~d\n', 'abcd'), ('abc\x1b[D\x1b[D\x1b[3~d\n', 'adc'), ('abc\x1bOD\x1bODx\n', 'axbc'), ('abc\x1b[Hx\x1b[Fy\n', 'xabcy'),
    ('abc\x1b[1~x\x1b[4~y\n', 'xabcy'), ('ab\x1b[15~\x1b[1;5Dc\n', 'acb'), ('ab\x1bD\x1bDx\x1bCy\n', 'xayb'), ('abc\x1bH\x1bM\x1bNx\n', 'bcx'),
    ('\x1b[A\n', 'echo four'), ('\x1bOA\x1bOA\n', 'ls three'), ('a5\x1b[7~3~\n', '3~a5'),
    (R + 'x' * 50 + '\x03ok\n', 'ok'), (R + '\x7f\x7fls\n', 'ls three'), (R + 'ls ' + R + ' ' + R + '\x15ok\n', 'ok'),
]
def search(a):
    exe, cwd, (keys, want) = a
    s = Shell(exe, cwd)
    for l in ('ls one', 'cat two', 'ls three', 'ls three', 'echo four'): s.key(l + '\n')
    for k in keys[:-1]: s.key(k)
    shown = s.t.rows()[s.t.y].rstrip()
    if R not in keys[-2:] and '(search' in shown and keys.count('x') == 0 and want and want not in shown: return '%r shows %r' % (keys, shown)
    got = s.line(); s.close() if want else s.close()
    return None if want is None or got == want else '%r gave %r, not %r' % (keys, got, want)

def listing(exe, cwd):
    s = Shell(exe, cwd); s.key('cat dir/\t'); a = s.t.rows(); s.key('\t'); g = [r.rstrip() for r in s.t.rows()]
    assert a[1].strip() == '', 'listed at the first Tab'
    assert g[:3] == ['# cat dir/', 'one  sub  two', '# cat dir/'], g[:4]
    s.key('t\t'); assert s.line() == 'cat dir/two '; s.close()
    for rows, cols in ((20, 32), (26, 40), (40, 53), (40, 64), (40, 80)):
        s = Shell(exe, cwd, rows, cols); s.key('ls many/file\t'); s.key('\t'); g = [r.rstrip() for r in s.t.rows()]
        assert g[0] != '' and g[-1] == '# ls many/file' or g.count('# ls many/file') == 2, g
        assert any(r.startswith('and ') and r.endswith(' more') for r in g), g
        n = sum(r.count('file') for r in g if r.startswith('file'))
        more = int([r for r in g if r.startswith('and ')][0].split()[1])
        assert n + more == 400, (rows, cols, n, more); s.close()
    # every command
    s = Shell(exe, cwd); s.key('\t'); s.key('\t'); t = ' '.join(s.t.rows()).split()
    assert sorted(t[1:-1]) == sorted(['cat', 'cp', 'less', 'bench', 'beep', 'only2', 'tool', 'cd', 'read', 'exit', 'export', 'exec']), t
    s.close()

def fuzz(a):
    exe, cwd, seed = a
    r = random.Random(seed); s = Shell(exe, cwd, 24, 80); seen = ''
    try:
        for _ in range(150):
            k = r.choice(['\t'] * 6 + ['\x02', '\x06', '\x7f', '\x17', '\x01', '\x05', '\x15', '\x10', '\x0e', '\n', '\x12'] +
                [' ', ' ', '"', "'", '\\', '/', ';', '>', '&', '|', '=', '$', 'cat ', 'dir/', 'many/', 'My', 'al', 'b', 'l', 'th', '.', 'e'])
            seen += k; s.key(k)
            if len(s.t.rows()[s.t.y].rstrip()) > 65: s.key('\x05'); s.key('\x15'); seen += '\x05\x15'
        s.key('\x05'); shown = s.t.rows()[s.t.y][2:s.t.x]
        if '^' not in shown and not shown.endswith('\\'):
            got = s.line()
            if got != shown: return 'seed %d: shows %r, has %r, keys %r' % (seed, shown, got, seen)
        return None
    except Exception as e: return 'seed %d: %r, keys %r, %s' % (seed, e, seen, s.raw[-600:])
    finally: s.close()

if __name__ == '__main__':
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 40
    with tempfile.TemporaryDirectory() as d:
        exe = build(d); cwd = d + '/w'; files(cwd)
        with ThreadPoolExecutor(8) as ex:
            bad = [x for x in ex.map(case, [(exe, cwd, c) for c in CASES]) if x]
            bad += [x for x in ex.map(search, [(exe, cwd, c) for c in SEARCH]) if x]
            bad += [x for x in ex.map(fuzz, [(exe, cwd, i) for i in range(n)]) if x]
        try: listing(exe, cwd)
        except AssertionError as e: bad.append('listing: %s' % e)
    print('\n'.join(bad)); print('%d cases, %d random sessions, %d failed' % (len(CASES) + len(SEARCH), n, len(bad)))
    sys.exit(bool(bad))
