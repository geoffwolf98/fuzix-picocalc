#!/usr/bin/env python3
"""Run watch on this computer, and check what it shows."""
import os, subprocess, sys, tempfile, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, '../less')); sys.path.insert(0, os.path.join(HERE, '../vi'))
import importlib.util
spec = importlib.util.spec_from_file_location('lesstest', HERE + '/../less/run.py')
less = importlib.util.module_from_spec(spec); spec.loader.exec_module(less)

with tempfile.TemporaryDirectory() as d:
    exe = d + '/watch'
    r = subprocess.run(['cc', '-w', '-g', '-O1', '-fsanitize=address,undefined', '-funsigned-char', '-o', exe,
        HERE + '/../../utils/watch.c'], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr)
    def go(args, rows, cols, wait=0.5):
        w = less.Less([exe] + args, rows, cols); w.idle(wait)
        return w, [l.rstrip() for l in w.t.rows()]
    def quit(w, k='q'):
        w.key(k); st = w.close(); assert st == 0, st
    w, g = go(['echo', 'hello;', 'echo', '"a\tb"'], 10, 40)
    assert g == ['Every 2s: echo hello; echo "a\tb"'.replace('\t', ' '), '', 'hello', 'a       b'] + [''] * 6, g
    quit(w)
    for rows, cols in ((20, 32), (40, 64), (40, 80)):       # too much, and it must not scroll
        w, g = go(['-t', 'seq 1000'], rows, cols)
        assert g == [str(i + 1) for i in range(rows - 1)] + [''], g; quit(w)
        w, g = go(['yes ' + 'x' * 100], rows, cols)          # never ends
        assert g[0].startswith('Every 2s: yes xxx') and len(g[0]) < cols and g[1] == '', g
        assert g[2:] == ['x' * cols] * (rows - 3) + [''], g; quit(w, '\x03')
    f = d + '/n'                                             # it runs again, and old text goes
    w, g = go(['-n1', 'echo x >> %s; if [ `cat %s | wc -l` = 1 ]; then echo long line; echo two; else echo x; fi' % (f, f)], 12, 60, 0.3)
    assert g[2:4] == ['long line', 'two'], g
    w.idle(1.3); g = [l.rstrip() for l in w.t.rows()]; assert g[2:4] == ['x', ''], g; quit(w)
    w, g = go(['-n', '60', 'echo', '`cat %s | wc -l`' % f], 12, 60, 0.3)   # a key: now
    n = open(f).read().count('x'); open(f, 'a').write('x\n'); w.key(' '); w.idle(0.3)
    assert w.t.rows()[2].strip() == str(n + 1), w.t.rows(); quit(w)
    w, g = go(['printf "\\033[31mred\\033[0m\\n"; echo err >&2; printf end'], 12, 60)
    assert g[2:5] == ['red', 'err', 'end'], g; quit(w)
    for a in ([], ['-n', '0', 'ls'], ['-n'], ['-x', 'ls'], ['-t'], ['x' * 600]):
        r = subprocess.run([exe] + a, capture_output=True, text=True); assert r.returncode == 1 and r.stderr.startswith(('watch', 'usage')), (a, r)
print('all right')
