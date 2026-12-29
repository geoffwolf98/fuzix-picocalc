#!/bin/sh
# Run every test that does not need a PicoCalc, side by side. Build first.
# Then run selftest on the PicoCalc itself.
cd "$(dirname "$0")" || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
one() {
	n=$1; shift
	if "$@" > "$W/$n" 2>&1; then echo "ok    $n"
	else echo "FAIL  $n"; tail -n 25 "$W/$n"; touch "$W/failed"; fi
}
one fat32 ./run.py &
one program-list ./programs.py &
one sd-folder sd/run.py &
one switching sh qemu/run.sh &
one filesystem sh filesys/run.sh &
one screen sh screen/run.sh &
one sdcard sh sdcard/run.sh &
one awk sh awk/run.sh &
one keyboard sh keyboard/run.sh &
one arm-programs arm/run.py &
one from-flash arm/run.py --flash &
one flash-loader flash/run.py &
one basic-from-flash sh basic/run.sh --flash &
one commands ./commands.sh -n 3 library shell commands &
one jumps sh jumps/run.sh &
one kernel-and-disk ./commands.sh -n 2 kernel swap disk &
one psram sh psram/run.sh &
one swap sh swap/run.sh &
one vi vi/run.py &
one less less/run.py &
one tab tab/run.py 24 &
one shell shell/run.py &
one watch watch/run.py &
one sockets sh net/run.sh &
one ftpd ftpd/run.py &
one web web/run.py &
one names dns/run.py &
one ptys sh pty/run.sh &
one ssh-login sh ssh/run.sh &
one rejoin sh wifi/run.sh &
one battery sh lowbat/run.sh &
one tracing sh trace/run.sh &
one sftp sh sftp/run.sh &
one signals sh signals/run.sh &
one c-library sh libc/run.sh &
one maths libc/maths.py &
one mkdir sh mkdir/run.sh &
one xargs sh xargs/run.sh &
one arguments sh exec/run.sh &
one time sh time/run.sh &
one users sh users/run.sh &
one busybox bash busybox/run.sh &
one nohup sh nohup.sh &
one reset sh reset.sh &
one sort-cut-tr text/run.py &
one basic sh basic/run.sh &
one basic-vi basic/vi.py &
one drawing sh graph/run.sh &
one sound sh sound/run.sh &
one frotz frotz/run.py 150 &
one python sh python/run.sh &
one python-from-flash sh python/run.sh --flash &
one c-compiler cc/run.py &
wait
[ ! -e "$W/failed" ]
