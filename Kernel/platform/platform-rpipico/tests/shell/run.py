#!/usr/bin/env python3
"""The shell on this computer: environments of many sizes, long words, unset,
and random scripts that must do the same in dash. usage: run.py [scripts]"""
import glob, os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
SH = os.path.join(HERE, '../../../../../Applications/V7/cmd/sh')
BASE = {'PATH': '/bin:/usr/bin'}

def build(d):
    os.makedirs(d + '/inc/readline'); open(d + '/inc/readline/readline.h', 'w').close()
    open(d + '/inc/syscalls.h', 'w').write('#include <stdint.h>\nstruct __dirent { uint16_t d_ino; char d_name[30]; };\n'
        'int _getdirent(int, void *, int);\n')
    exe = d + '/sh'
    src = [f for f in glob.glob(SH + '/*.c') if not f.endswith('complete.c')]
    r = subprocess.run('set -e; cc -m32 -w -c -o %s/pc.o %s/pc.c; cc -m32 -w -g -O1 -funsigned-char -std=gnu89 -fcommon '
        '-fno-builtin -D_GNU_SOURCE -Dsbrk=fz_sbrk -Dgetpid=fz_getpid -I%s/inc -include stdint.h -o %s %s %s/pc.o'
        % (d, HERE, d, exe, ' '.join(src), d), shell=True, capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr[-3000:])
    return exe

def go(exe, text, env=BASE):
    try: r = subprocess.run([exe], input=text.encode(), capture_output=True, env=env, timeout=20)
    except subprocess.TimeoutExpired: return 'hangs'
    return r.stdout.decode('latin-1')

def environment(a):
    exe, n, l, cmd = a
    e = dict(BASE, **{'V%d' % i: 'x' * l for i in range(n)})
    got = dict(x.split('=', 1) for x in go(exe, cmd + '\n', e).split('\n') if '=' in x)
    return None if all(got.get(k) == v for k, v in e.items()) else '%s with %d variables of %d: %d came' % (cmd, n, l, len(got))

def long(n):
    w, many = 'a' * n, ' '.join(map(str, range(n)))
    return [('echo %s b' % w, w + ' b'), ('echo "%s" \'x%s\' b' % (w, w), '%s x%s b' % (w, w)),
        ('A=%s; export A; echo $A c; env | grep "^A="' % w, '%s c\nA=%s' % (w, w)),
        ('A=`echo %s`; echo $A `echo %s | tr " " "\\012"`' % (w, many), w + ' ' + many),
        ('for i in %s; do echo $i; done' % many, many.replace(' ', '\n')), ('cat <<E\n%s\nx\nE\necho z' % w, w + '\nx\nz'),
        ('echo %s q r | ( read A B; echo $A.$B )' % w, w + '.q r')]

UNSET = [('A=1; B=2; export A B; unset A; echo "[$A][$B]"; env | grep "^[AB]="', '[][2]\nB=2'), ('unset NOPE; echo $?', '0'),
    ('A=1; export A; unset A; A=5; env | grep "^A="; echo $A', '5'), ('A=1; B=2; unset A B; echo "[$A$B]"', '[]'),
    ('cd /; unset HOME; env | grep "^HOME="; pwd', '/'), ('( unset PATH; echo no ) 2>/dev/null; echo ok', 'ok')]

def script(r):
    lines = []; names = 'ABCDE'
    for _ in range(r.randint(3, 14)):
        v, u = r.choice(names), r.choice(names)
        w = ''.join(r.choice('abcxyz01_.') for _ in range(r.choice([1, 5, 60, 400, 509, 900, 2500])))
        lines.append(r.choice(['%s=%s' % (v, w), '%s="${%s} %s"' % (v, u, w), 'export ' + v, 'echo "$%s" %s' % (v, w), 'unset ' + v,
            '%s=`echo %s $%s`' % (v, w, u), 'for i in $%s %s q; do echo $i; done' % (v, w), 'env | grep "^[A-E]=" | sort',
            'case "$%s" in *%s*) echo yes;; *) echo no;; esac' % (v, w[:3]), 'cat <<EOF\n%s $%s\nEOF' % (w, v),
            'set %s $%s z; echo $# $1' % (w, v), '( %s=%s; echo $%s ) | wc -c' % (v, w, v)]))
    return '\n'.join(lines) + '\n'

def same(a):
    exe, text, want = a
    got = go(exe, text + '\n')
    if want is None: want = go('dash', text + '\n')
    return None if got.rstrip('\n') == want.rstrip('\n') else '%r gave %r, not %r' % (text[:90], got[:90], want[:90])

def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    with tempfile.TemporaryDirectory() as d, ThreadPoolExecutor(os.cpu_count()) as p:
        exe = build(d)
        env = [(exe, n_, l, c) for n_ in range(40) for l in (0, 3, 10, 33, 90, 300) for c in ('env', 'X=1 env')]
        cases = [(exe,) + c for l in (5, 400, 505, 511, 512, 513, 600, 1500, 3000, 9000) for c in long(l)] + [(exe,) + c for c in UNSET]
        cases += [(exe, script(random.Random(s)), None) for s in range(n)]
        odd = subprocess.run(['env', '-i', 'a.b=1', '1x=2', '=3', 'PATH=/bin:/usr/bin', 'OK=4', exe, '-c', 'echo $OK'], capture_output=True).stdout
        bad = ['a name that is not one ends it'] if odd != b'4\n' else []
        bad += [x for x in list(p.map(environment, env)) + list(p.map(same, cases)) if x]
    for b in bad[:20]: print(b)
    print('%d environments, %d scripts, %d wrong' % (len(env), len(cases), len(bad)))
    return bool(bad)
sys.exit(main())
