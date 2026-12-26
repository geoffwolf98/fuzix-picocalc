REM files
f%=OPENOUT("data.txt")
IF f%=0 THEN PRINT "cannot create": END
FOR I%=1 TO 600: PRINT#f%, I%, "line "+STR$(I%), I%/4: NEXT
BPUT#f%, 65: PRINT "size ";EXT#f%;" at ";PTR#f%
CLOSE#f%
f%=OPENIN("data.txt"): s=0
FOR I%=1 TO 600: INPUT#f%, a%, a$, b
IF a%<>I% OR a$<>"line "+STR$(I%) OR b<>I%/4 THEN PRINT "wrong at ";I%: END
s+=b: NEXT
PRINT "read all, sum ";s;" then ";BGET#f%;" eof ";EOF#f%
PTR#f%=0: INPUT#f%, a%: PRINT "first again ";a%
CLOSE#f%
f%=OPENUP("data.txt"): PTR#f%=300: BPUT#f%, 42: PTR#f%=300: PRINT "updated ";BGET#f%: PTR#f%=299: b%=BGET#f%: PRINT PTR#f%: CLOSE#f%
PRINT OPENIN("not there")
ON ERROR PRINT REPORT$;" (";ERR;")": END
CHAIN "no such program"
