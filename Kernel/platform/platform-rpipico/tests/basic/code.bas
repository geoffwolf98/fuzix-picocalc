DIM code% 100
FOR pass%=0 TO 2 STEP 2
P%=code%
[OPT pass%
adds r0,r0,#1
bx lr
]
NEXT
A%=41: PRINT USR(code%)
INSTALL "../../../../../Applications/bbcbasic/lib/datelib.bbc"
INSTALL "../../../../../Applications/bbcbasic/lib/stringlib.bbc"
INSTALL "../../../../../Applications/bbcbasic/lib/fnusing.bbc"
INSTALL "../../../../../Applications/bbcbasic/lib/arraylib.bbc"
PRINT FN_date$(FN_mjd(26,12,2026),"ddd d MMM yyyy")
PRINT FN_upper("hello world"), FNusing("###,###.##",12345.678)
DIM a(1,1): a()=2,0,0,4: PROC_invert(a()): PRINT a(0,0),a(1,1)
HIMEM=HIMEM+20000: DIM big% 90000: PRINT "more memory"
