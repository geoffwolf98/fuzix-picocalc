#!/bin/sh
# reset and tset on a terminal that was left in a mess
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; cd "$W" || exit 1
cc -w -g -fsanitize=address,undefined -o reset "$H/../utils/reset.c" && ln reset tset || exit 1
export ASAN_OPTIONS=detect_leaks=0
python3 - <<'E2'
import os, pty, subprocess, termios as T, sys
bad = 0
def ok(what, good):
    global bad
    if not good: bad += 1; print('FAIL', what)
for name in ('reset', 'tset'):
    for erase, want in ((b'\x7f', b'\x7f'), (b'\x08', b'\x08'), (b'x', b'\x08')):
        m, s = pty.openpty()
        a = T.tcgetattr(s); a[0] = a[1] = a[3] = 0; a[6] = [b'\x01'] * len(a[6]); a[6][T.VERASE] = erase
        T.tcsetattr(s, T.TCSANOW, a)
        r = subprocess.run(['./' + name], stdin=s, stdout=s, stderr=s); a = T.tcgetattr(s)
        ok(name + ' ends well', r.returncode == 0)
        ok(name + ' keys', a[3] & T.ICANON and a[3] & T.ECHO and a[3] & T.ISIG and a[0] & T.ICRNL and a[1] & T.OPOST and a[1] & T.ONLCR)
        ok(name + ' codes', (a[6][T.VINTR], a[6][T.VEOF], a[6][T.VERASE]) == (b'\x03', b'\x04', want))
        out = os.read(m, 999)
        ok(name + ' cursor', b'\x1b[?25h' in out); ok(name + ' clears', (b'\x1b[J' in out) == (name == 'reset'))
        os.close(m); os.close(s)
    r = subprocess.run(['./' + name], stdin=subprocess.DEVNULL, capture_output=True)
    ok(name + ' without a terminal', r.returncode == 1 and b'not a terminal' in r.stderr and not r.stdout)
    ok(name + ' usage', subprocess.run(['./' + name, '-x'], capture_output=True).returncode == 1)
print('reset: %d wrong' % bad); sys.exit(bad != 0)
E2
