#!/bin/sh
# xargs: no name gets lost, also when they are long, and it says when a command failed.
# The kernel takes at most 4096 characters: ./cmd here does the same
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; cd "$W" || exit 1; bad=0
cc -w -o x "$H/../../../../../Applications/util/xargs.c" || exit 1
cat > cmd <<'C'
#!/bin/sh
n=0; for a in ./cmd "$@"; do n=$((n + ${#a} + 1)); done
[ $n -le 4096 ] || { echo "too long: $n" >&2; exit 1; }
echo "$#" >> count; for a; do echo "$a"; done
C
chmod +x cmd
eq() { [ "$2" = "$3" ] || { bad=1; echo "FAIL: $1: $2, not $3"; }; }
seq 1 300 | sed 's|^|/usr/include/sys/a_rather_long_name_|' > long
./x ./cmd < long > out; eq "ends with" $? 0; cmp long out || bad=1
seq 1 95 > short; rm -f count; ./x ./cmd < short | cmp - short || bad=1
eq "all at once" "$(cat count)" 95
seq 1 1100 > many; rm -f count; ./x ./cmd < many | cmp - many || bad=1
eq "500 at a time" "$(tr '\n' ' ' < count)" "500 500 100 "
rm -f count; ./x -n 7 ./cmd < short | cmp - short || bad=1; eq "7 at a time" "$(sort -rn count | head -1)" 7
./x -s 60 ./cmd < long | cmp - long || bad=1
rm -f count; ./x ./cmd < /dev/null; eq "nothing to do" "$(ls count 2>&1 | wc -l)$(ls count 2>/dev/null)" 1
echo a | ./x false; eq "a command that fails" $? 1
echo a | ./x ./none 2> err; eq "no such command" $? 1; grep -q "^./none:" err || bad=1
head -c 4200 /dev/zero | tr '\0' x | ./x ./cmd 2> /dev/null; eq "one that is too long" $? 1
python3 "$H/fuzz.py" || bad=1
[ $bad = 0 ] && echo "xargs: all ok"; exit $bad
