#!/usr/bin/env python3
"""*VI in BBC BASIC: vitest.c takes the place of vi, and puts texts prepared here in the file"""
import os, random, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); P = H + '/../..'; A = P + '/../../../Applications/bbcbasic'
W = tempfile.TemporaryDirectory(dir=P + '/tests', prefix='basicvi-')
subprocess.run(['arm-none-eabi-gcc', '-mcpu=cortex-m33', '-mthumb', '-mfloat-abi=soft', '-mword-relocations', '-Os', '-w', '-fno-builtin', '-isystem', P + '/../../../Library/include',
                '-c', H + '/vitest.c', '-o', W.name + '/vitest.o'], check=True)
os.mkdir(W.name + '/b'); os.rename(W.name + '/vitest.o', W.name + '/b/vitest.o')
r = subprocess.run(['bash', A + '/build.sh', W.name + '/b'], env=dict(os.environ, VITEST='-DVITEST'), capture_output=True, text=True)
B = W.name + '/b/bbcbasic'
if not os.path.exists(B): sys.exit(r.stdout + r.stderr[-2000:])
bad = []; count = [0]

def go(keys, edits=(), files={}, args=()):
    """What is seen, the texts that vi was given, and the files afterwards"""
    d = tempfile.mkdtemp(dir=W.name)
    for i, t in enumerate(edits): open(d + '/edit%d' % (i + 1), 'wb').write(t.encode('latin-1'))
    for n, t in files.items(): open(d + '/' + n, 'wb').write(t if isinstance(t, bytes) else t.encode('latin-1'))
    r = subprocess.run([sys.executable, P + '/tests/arm/run.py', '--big', '--tty', B, *args], input='\r'.join(list(keys) + ['QUIT', '']).encode('latin-1'), capture_output=True, cwd=d)
    out = r.stdout.decode('latin-1')
    texts = [t.replace('\r\n', '\n') for t in re.findall(r'<<<\r*\n(.*?)>>>\r*\n', out, re.S)]
    after = {n: open(d + '/' + n, 'rb').read() for n in os.listdir(d)}
    for n in list(after):
        if re.fullmatch(r'bbc\w+\.bas', n): after['kept'] = after.pop(n)
    return out, texts, after

def ok(what, good, show=''):
    count[0] += 1
    if not good: bad.append('%s: %s' % (what, str(show)[-900:]))

def same(path):
    """The text of a program, read back, is the same program"""
    n = os.path.basename(path); f = {n: open(path, 'rb').read()}
    out, t, g = go(['SAVE "one.bbc"', '*VI', 'SAVE "two.bbc"'], [], f, ['-load', n])
    if not t: return ok(n, False, out)
    ok(n + ' not changed', g.get('one.bbc') == g.get('two.bbc'))
    # a CR in the first line makes it another text of the same program
    out, t2, g = go(['SAVE "one.bbc"', '*vi', 'SAVE "two.bbc"', '*VI'], [t[0].replace('\n', '\r\n', 1)], f, ['-load', n])
    ok(n + ' again', len(g.get('one.bbc', b'')) > 9 and g.get('one.bbc') == g.get('two.bbc') and len(t2) == 2 and t2[0] == t2[1], out)

prog = ['10 A=1', '20 FOR I=1 TO 3', '30 PRINT I*A', '40 NEXT', '50 GOTO 70', '60 PRINT "no"', '70 PRINT "end"']
def case(what, keys, edits, see=(), not_see=(), kept=None, texts=None):
    out, t, g = go(keys, edits)
    ok(what, all(x in out for x in see) and not any(x in out for x in not_see) and g.get('kept') == (kept and kept.encode('latin-1')) and (texts is None or t[-1] == texts), (out, t, g.get('kept')))
def lines(*l): return ''.join(x + '\n' for x in l)

def main():
    jobs = []
    p = ThreadPoolExecutor(os.cpu_count())
    def c(*a, **k): jobs.append(p.submit(case, *a, **k))
    for d in (A + '/examples', A + '/lib', H):
        jobs += [p.submit(same, d + '/' + f) for f in sorted(os.listdir(d)) if f.endswith(('.bas', '.bbc'))]
    old = lines('   10 A=1', '   20 FOR I=1 TO 3', '   30   PRINT I*A', '   40 NEXT', '   50 GOTO 70', '   60 PRINT "no"', '   70 PRINT "end"')
    c('as text', prog + ['*VI'], [], texts=old)
    c('variables stay when nothing changed', prog + ['Q=42', '*VI', 'PRINT "Q";Q'], [], ['Q42\r'])
    c('a change', prog + ['*VI', 'RUN'], [old.replace('"end"', '"changed"')], ['changed\r'])
    c('variables are gone after one', prog + ['Q=42', '*VI', 'PRINT Q'], [old.replace('"end"', '"new"')], ['No such variable'])
    c('new lines get numbers', prog + ['*VI', '*VI'], [old.replace('   60', 'PRINT "x"\nPRINT "y"\n   60') + 'PRINT "z"\n\n'], texts=old.replace('   60', '   53 PRINT "x"\n   56 PRINT "y"\n   60') + '   80 PRINT "z"\n')
    c('first line', prog + ['*VI', '*VI'], ['REM hello\n' + old], texts='    5 REM hello\n' + old)
    c('some without a number stay so', ['*VI', '*VI', '*VI'], ['PRINT 1\n100 PRINT 2\nPRINT 3\n', 'PRINT 1\nPRINT 4\n100 PRINT 2\nPRINT 3\n'], [], ['not in order'], texts='      PRINT 1\n      PRINT 4\n  100 PRINT 2\n      PRINT 3\n')
    c('no room for a number', ['10 PRINT 1', '11 PRINT 2', '*VI', 'RENUMBER', '*VI'], ['10 PRINT 1\nPRINT 9\n11 PRINT 2\n'], ['RENUMBER\r'], texts='   10 PRINT 1\n   20 PRINT 9\n   30 PRINT 2\n')
    c('not in order', ['10 PRINT 1', '*VI'], ['20 PRINT 1\n10 PRINT 2\n'], ['not in order'])
    c('in order says nothing', ['10 PRINT 1', '*VI', 'RUN'], ['10 PRINT 1\n20 PRINT 2\n'], ['         2'], ['not in order'])
    c('from nothing, no numbers', ['*VI', 'RUN', '*VI'], ['PRINT "one"\n\nPRINT "two"\n'], ['one\r', 'two\r'], texts='      PRINT "one"\n      \n      PRINT "two"\n')
    c('all gone', prog + ['*VI', '*VI'], [''], texts='')
    c('no end of line', ['*VI', 'RUN'], ['10 PRINT "last"'], ['last\r'])
    for what, t, why in (('long line', old + '80 PRINT "' + 'a' * 300 + '"\n', 'Line 8 of the text\r\nis too long'), ('very long line', old + '80 REM ' + 'b' * 9000 + '\n', 'Line 8 of the text\r\nis too long'),
                         ('worst line', old + '80 GOTO ' + '1,' * 990 + '1\n', 'Line 8 of the text\r\nis too long'), ('number', old + '70000 PRINT\n', 'Line 8 of the text\r\nhas a number above'),
                         ('memory full', ''.join('%d REM %s\n' % (i, 'x' * 200) for i in range(1, 900)), 'the memory is full')):
        c(what, prog + ['Q=1', '*VI', 'RUN'], [t], [why, '\nend\r'], kept=t, texts=old)
    c('longest line', prog + ['*VI', 'RUN'], [old + '80 PRINT "' + 'a' * 240 + 'Z"\n'], ['a\r\nZ\r'], ['too long'])
    c('many keywords in a line', ['*VI', '*VI'], ['10 ' + ':'.join(['ENDPROC'] * 120) + '\n'], [], ['too long'], texts='   10 ' + ':'.join(['ENDPROC'] * 120) + '\n')
    c('nearly full', ['*VI', '*VI'], [''.join('%d REM %s\n' % (i, 'x' * 200) for i in range(1, 420))], [], ['Line'], texts=''.join('%5d REM %s\n' % (i, 'x' * 200) for i in range(1, 420)))
    c('WIDTH does not cut', ['WIDTH 20', '10 PRINT "' + 'w' * 60 + '"', '*VI'], [], texts='   10 PRINT "' + 'w' * 60 + '"\n')
    c('LISTO does not matter', ['LISTO 0'] + prog + ['*VI', 'LIST'], [], ['\n   30PRINT I*A'], texts=old)
    c('strings', ['*VI', '*VI'], ['10 PRINT "a  b\tc \xe9 \x7f"\n20 *help  Me\n30 DATA one,  Two \n40 REM  Print it\n'], texts='   10 PRINT "a  b\tc \xe9 \x7f"\n   20 *help  Me\n   30 DATA one,  Two \n   40 REM  Print it\n')
    c('from a program', ['10 *VI', '20 PRINT "on"', 'RUN', 'PRINT "still"'], ['5 PRINT\n'], ['Not in a program', 'still\r'], ['<<<'])
    c('from a PROC', ['10 DEF PROCa', '20 *VI', '30 ENDPROC', 'PROCa'], [], ['Not in a program'], ['<<<'])
    c('after an error in the program', ['10 ERROR 5,"mine"', 'RUN', '*VI', 'RUN'], ['10 PRINT "good"\n'], ['good\r'])
    c('after ON ERROR', ['10 ON ERROR PRINT "trap":END', '20 ERROR 5,"x"', 'RUN', '*VI', 'RUN'], ['10 PRINT "good"\n'], ['trap', 'good\r'])
    c('in a loop typed at once', prog + ['FOR I=1 TO 2:*VI', 'PRINT "goes on"'], [old + '80 REM\n'], ['goes on\r'])
    c('*SPOOL', prog + ['*SPOOL sp', '*VI', '*SPOOL', 'PRINT "ok"'], [], ['Not with', 'ok\r'], ['<<<'])
    c('still *VOICE and *V.', ['*VOICE 1 1', 'PRINT "ok"'], [], ['ok\r'])
    # random programs, changed at random
    def rnd(seed):
        r = random.Random(seed); st = ['PRINT "a b";X%', 'FOR I=1 TO 5', 'NEXT', 'IF X%=3 THEN GOTO 30 ELSE GOSUB 40', 'A$="PRINT"+CHR$(65)', 'REPEAT', 'UNTIL TRUE', 'DEF PROCtest(a,b)', 'ENDPROC', 'REM Say PRINT', 'DATA 1,x', 'WHILE X%<3', 'ENDWHILE',
             'ON X% GOTO 10,20,65535', 'total=&FF+TOP', 'PROCtest(1,2):PRINT TAB(3);FNx', '*DIR /tmp', 'CASE X% OF', 'WHEN 1:X%=2', 'OTHERWISE', 'ENDCASE', 'TIME=0:PAGE=PAGE', 'MID$(A$,2)="x"', '']
        t = ''; n = 0
        for _ in range(r.randint(1, 60)): n += r.randint(1, 30); t += '%d %s\n' % (n, ':'.join(r.choice(st) for _ in range(r.choice([1, 1, 2, 4]))) if r.random() < .9 else r.choice(st))
        out, x, g = go(['*VI', 'SAVE "one.bbc"', '*VI', 'SAVE "two.bbc"', '*VI'], [t])
        if len(x) != 3: return ok('random %d' % seed, False, out)
        got = [re.sub(r'\s+', '', l) for l in x[1].splitlines()]; want = [re.sub(r'\s+', '', l) for l in t.splitlines()]
        ok('random %d' % seed, got == want, [y for y in zip(got, want) if y[0] != y[1]][:3])
        out, x2, g = go(['*VI', 'SAVE "one.bbc"', '*VI', 'SAVE "two.bbc"'], [t, x[1].replace('\n', '\r\n')])
        ok('random %d the same program' % seed, g.get('one.bbc') == g.get('two.bbc') and len(g.get('one.bbc', b'')) > 5, out)
    jobs += [p.submit(rnd, i) for i in range(int(sys.argv[1]) if len(sys.argv) > 1 else 40)]
    for j in jobs: j.result()
main()
for b in bad[:8]: print('FAIL', b)
print('*VI: %d checks, %d wrong' % (count[0], len(bad))); sys.exit(bad != [])
