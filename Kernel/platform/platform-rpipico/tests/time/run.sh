#!/bin/sh
# How time prints what it measured: with a clock that says what we tell it
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; bad=0
cat > "$W/fake.h" <<'C'
#include <sys/times.h>
#include <unistd.h>
#define tms mytms
struct mytms { clock_t tms_utime, tms_stime, tms_cutime, tms_cstime, tms_etime; };
#define times mytimes
#define sysconf(x) 200
#include <stdlib.h>
static int mytimes(struct mytms *t) { static int n; if (n++) { t->tms_etime = 5000 + atol(getenv("REAL")); t->tms_cutime = 7 + atol(getenv("USER_")); t->tms_cstime = 9; } else { t->tms_etime = 5000; t->tms_cutime = 7; t->tms_cstime = 9; } return 0; }
C
cc -w -include "$W/fake.h" -o "$W/time" "$H/../../../../../Applications/V7/cmd/time.c" || exit 1
t() { got=$(REAL=$1 USER_=$2 "$W/time" sh -c "exit 3" 2>&1; echo "=$?"); [ "$got" = "$3" ] || { bad=1; echo "FAIL $1 $2: $got"; }; }
t 84 1 "
real        0.42
user        0.00
sys         0.00
=3"
t 12484 11998 "
real     1:02.42
user       59.99
sys         0.00
=3"
t 7212401 200 "
real 10:01:02.00
user        1.00
sys         0.00
=3"
[ "$(REAL=1 USER_=1 "$W/time" ./none 2>&1 | head -1)" = "./none: No such file or directory" ] || bad=1
REAL=1 USER_=1 "$W/time" sh -c 'kill -9 $$' > /dev/null 2>&1; [ $? = 137 ] || { echo "FAIL killed"; bad=1; }
[ $bad = 0 ] && echo "time: all ok"; exit $bad
