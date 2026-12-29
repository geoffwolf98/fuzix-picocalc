# The tests of Toybox

`convert.py` turns the tests of [Toybox](https://landley.net/toybox/) 0.8.11 (tests/*.test,
by Rob Landley and others, licence 0BSD) into scripts for the shell of FUZIX, and
`testing` runs them on the PicoCalc. The tests themselves are not in here: unpack Toybox
somewhere, only its folder `tests` is read.

    make -C tests/toybox
    sh tests/toybox/run.sh ~/toybox-0.8.11/tests 'ssh root@192.168.0.43' ls mv rm

Nothing of Toybox runs on the PC. On the PicoCalc the scripts run as user 100, in /tmp/tb1,
and a command that takes more than 15 seconds is stopped.

Many tests fail and are no fault: they want options that our commands do not have, or
symbolic links, or other spacing. So read the log and do not count.
