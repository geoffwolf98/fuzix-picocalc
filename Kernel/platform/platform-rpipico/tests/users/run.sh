#!/bin/sh
# adduser, addgroup, deluser and delgroup on this computer, in a folder of their own
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; bad=0; n=0
export ASAN_OPTIONS=detect_leaks=0
mkdir "$W/bin"; cc -w -g -DON_PC -fsanitize=address,undefined -include "$H/host.h" -I "$H/../../utils/busybox" -o "$W/bin/adduser" "$H"/../../utils/busybox/*.c || exit 1
for i in addgroup deluser delgroup; do ln -s adduser "$W/bin/$i"; done
printf '#!/bin/sh\necho "passwd $*"\n' > "$W/bin/passwd"; chmod +x "$W/bin/passwd"
cd "$W" || exit 1; PATH=$W/bin:$PATH; mkdir etc
printf 'root::0:0::/root:/bin/fsh\ntop::100:100:Shows what is running:/:/bin/top\n' > etc/passwd; echo 'root:x:0:' > etc/group; cp etc/passwd first; cp etc/group firstg
# t RESULT "OUTPUT" COMMAND: what it says and how it ends
t() { n=$((n + 1)); r=$1; o=$2; shift 2; g=$("$@" 2>&1); e=$?; [ "$e" = "$r" ] && [ "$g" = "$o" ] || { bad=$((bad + 1)); echo "FAIL $*: ends with $e: $g"; }; }
has() { n=$((n + 1)); grep -qxF -- "$2" "etc/$1" || { bad=$((bad + 1)); echo "FAIL no $2 in $1:"; cat "etc/$1"; }; }
hasnt() { n=$((n + 1)); grep -qF -- "$2" "etc/$1" && { bad=$((bad + 1)); echo "FAIL $2 in $1"; }; }
t 0 "chown home/ann 1000:1000
passwd ann" adduser ann
has passwd "ann:x:1000:1000::home/ann:/bin/fsh"; has group "ann:x:1000:"
[ -d home/ann ] || { echo "FAIL no home"; bad=$((bad + 1)); }
t 0 "" adduser -DH -g "Bob B" -s /bin/sh -h /nowhere -u 1005 bob
has passwd "bob:x:1005:1005:Bob B:/nowhere:/bin/sh"
t 0 "chown home/cy 1001:1000" adduser --disabled-password --ingroup=ann cy
has passwd "cy:x:1001:1000::home/cy:/bin/fsh"; has group "ann:x:1000:cy"
t 1 "adduser: user 'ann' in use" adduser ann
t 1 "adduser: uid '1005' in use" adduser -u 1005 dan
t 1 "adduser: 99999: has to be a number from 0 to 30000" adduser -u 99999 dan
t 1 "adduser: unknown group none" adduser -G none dan
t 1 "adduser: illegal character with code 46 at position 0" adduser ..
t 1 "adduser: illegal character with code 58 at position 1" adduser a:b
t 1 "adduser: no : in a value" adduser -g "x:0:0" dan
t 1 "adduser: only root can do this" env NOTROOT=1 adduser dan
t 0 "" adduser -SH daemon
has passwd "daemon:x:101:101::home/daemon:/bin/false"; has group "daemon:x:101:"
t 0 "" deluser daemon
hasnt group daemon
t 0 "" addgroup games
has group "games:x:1001:"
t 1 "addgroup: group 'games' in use" addgroup games
t 0 "" addgroup -g 50 staff
has group "staff:x:50:"
t 0 "" addgroup bob games
t 0 "" adduser ann games
t 0 "" addgroup bob games
has group "games:x:1001:bob,ann"
t 1 "addgroup: unknown user zed" addgroup zed games
t 1 "delgroup: 'ann' still has 'ann' as their primary group!" delgroup ann
t 0 "" delgroup bob games
has group "games:x:1001:ann"
touch home/cy/file; mkdir home/cy/dir; ln -s ../../../first home/cy/dir/link; ln -s "$W" home/cy/link
t 0 "" deluser --remove-home cy
hasnt passwd cy; hasnt group cy
[ ! -e home/cy ] && [ -s first ] && [ -d home/ann ] || { echo "FAIL what it deleted"; bad=$((bad + 1)); }
t 1 "deluser: / is not a folder in /home: it stays" deluser --remove-home top
has passwd "top::100:100:Shows what is running:/:/bin/top"
t 1 "deluser: root stays" deluser root
t 1 "deluser: unknown user zed" deluser zed
t 1 "delgroup: unknown group zed" delgroup zed
t 0 "" deluser bob
t 0 "" delgroup games
t 0 "" delgroup staff
t 0 "" deluser ann
[ -d home/ann ] || { echo "FAIL home is gone"; bad=$((bad + 1)); }
t 0 "adduser: home/ann is there already: its owner is not changed" adduser -D ann
t 0 "" deluser ann
cmp first etc/passwd && cmp firstg etc/group || bad=$((bad + 1))
[ -e etc/passwd- ] && [ ! -e etc/passwd+ ] || { echo "FAIL copies"; bad=$((bad + 1)); }
echo "$n checks of the user tools, $bad bad"; exit $bad
