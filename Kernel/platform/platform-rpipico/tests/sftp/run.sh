#!/bin/sh
# utils/sftp-server.c, built for this computer, with its own sftp and scp
cd "$(dirname "$0")" || exit 2
S=$PWD/../../utils/sftp-server.c
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
${CC:-gcc} -Wall -Wno-format-truncation -funsigned-char -fsanitize=address,undefined -g -o "$W/server" "$S" || exit 2
cd "$W" || exit 2
mkdir a a/sub b
head -c 1500000 /dev/urandom > a/big; echo hi > a/small; : > a/empty; echo x > "a/sub/with space"
touch -d "2020-01-02 03:04" a/small; chmod 640 a/small
i=0; while [ $i -lt 60 ]; do echo $i > a/sub/file$i; i=$((i + 1)); done
bad=0
ok() { if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FAIL $1: $2, not $3"; bad=1; fi; }
sftp -q -b - -D ./server > out 2>&1 <<X
cd $W/b
put -r $W/a .
get -r a $W/back
mkdir q
rmdir q
rename a/small a/new
rename a/new a/empty
chmod 600 a/empty
-rm a/sub
-ls none
cd ../b/./a/..
pwd
reget a/big $W/again
X
ok session $? 0
rm -f a.list; diff -r a back > /dev/null; ok "there and back" $? 0
cmp -s a/big again; ok "one file" $? 0
ok "rename and chmod" "$(stat -c %a b/a/empty) $(cat b/a/empty)" "600 hi"
ok "folder is still there" "$(ls b/a/sub | wc -l)" 61
ok "short name" "$(grep directory: out)" "Remote working directory: $W/b"
scp -q -D ./server -rp a "x:$W/up" && scp -q -D ./server -rp "x:$W/up" down
diff -r a down > /dev/null; ok "scp there and back" $? 0
ok "date and rights" "$(stat -c '%a %Y' down/small)" "$(stat -c '%a %Y' a/small)"
# Nonsense must end it, not crash it
for seed in $(seq 40); do
	python3 -I -c "
import random, struct, sys
random.seed($seed); w = sys.stdout.buffer
def m(b): w.write(struct.pack('>I', len(b)) + b)
def s(b): return struct.pack('>I', len(b)) + b
m(b'\x01\0\0\0\x03')
for i in range(400):
    t = random.choice([4, 5, 7, 8, 11, 12, 16, 17, 18, 20, 200, 99])
    n = random.choice([0, 1, 7, 255, 256, 257, 4000])
    m(bytes([t]) + struct.pack('>I', i) + random.choice([b'', s(b'/' * n), s(b'1'), s(b'0'), struct.pack('>I', 0xffffffff if i > 390 else 3), s(b'0') + b'\0' * 12, s(b'none/' + b'x' * n)]) + b''.join(struct.pack('>I', random.choice([0, 0, 0, 1, 2, 4, 26, 5000 if i > 390 else 9])) for _ in range(25)) + bytes(9000))
" 2> /dev/null | ./server 2> err | wc -c >> answered
	grep -q "ERROR\|runtime error" err && { echo "FAIL nonsense, seed $seed"; head -5 err; bad=1; }
done
ok nonsense "$bad" 0
[ "$(awk '{n += $1} END {print (n > 60000)}' < answered)" = 1 ]; ok "and it was answered" $? 0
exit $bad
