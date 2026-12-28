#!/bin/sh
# nohup on a terminal of its own that then goes away
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; cd "$W" || exit 1
cc -w -g -fsanitize=address,undefined -o nohup "$H/../utils/nohup.c" || exit 1
export ASAN_OPTIONS=detect_leaks=0
python3 - <<'E'
import os, pty, time, sys
bad = 0
def go(cmd, wait=.6):
    pid, fd = pty.fork()
    if pid == 0: os.execv('/bin/sh', ['sh', '-c', cmd])
    time.sleep(wait); os.close(fd); os.waitpid(pid, 0); time.sleep(1.4)
def ok(what, good):
    global bad
    if not good: bad += 1; print('FAIL', what)
def answer(cmd): return os.waitstatus_to_exitcode(os.system(cmd))
read = lambda f: open(f).read() if os.path.exists(f) else None
go("./nohup sh -c 'sleep 1; echo out; echo err >&2; cat; echo end' & sh -c 'sleep 1; echo x >plain' & wait")
ok('goes on', read('nohup.out') == 'out\nerr\nend\n'); ok('without it, it stops', read('plain') is None)
go("./nohup echo more >o 2>e"); ok('own output', read('o') == 'more\n' and read('e') == '')
go("./nohup echo more"); ok('at the end', read('nohup.out') == 'out\nerr\nend\nmore\n')
os.mkdir('ro'); os.mkdir('home'); os.chmod('ro', 0o555)
if os.geteuid(): go("cd ro; HOME=../home ../nohup echo home"); ok('home', read('home/nohup.out') == 'home\n')
os.chmod('ro', 0o755)
ok('no command', answer('./nohup 2>/dev/null') == 127)
ok('none', answer('./nohup ./none 2>/dev/null') == 127)
ok('not a program', answer('./nohup ./ro 2>/dev/null') == 126)
ok('its answer', answer('./nohup sh -c "exit 5" </dev/null') == 5)
print('nohup:', 'all ok' if not bad else '%d bad' % bad); sys.exit(bad != 0)
E
