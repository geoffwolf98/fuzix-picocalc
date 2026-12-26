REM strings, arrays, structures, time
DIM a(3), b(3), c(3,3), s{x%, y, n$}
a()=1,2,3,4: b()=a()*2: PRINT SUM(b()), MOD(a())
s.x%=7: s.y=1.5: s.n$="struct": PRINT s.x%, s.y, s.n$
PRINT ASC("A"), CHR$(66), VAL("12.5xyz"), STR$(3.25), STR$~(255), LEFT$("hello",2), EVAL("2*(3+4)")
A$="hello": MID$(A$,2,1)="u": PRINT A$, INSTR(A$,"l")
PRINT 7 AND 3, 7 OR 8, 7 EOR 2, NOT 0, 1<<4, -16>>1, -16>>>28
PRINT ABS(-3), SGN(-2), INT(-1.5), SQR(16), DEG(PI), RAD(180), ACS(0), ASN(1), ATN(1), COS(PI)
@%=&20209: PRINT 1/3, 2/3: @%=&90A
t%=TIME: REPEAT: UNTIL TIME>=t%+20: PRINT "time runs"
DATA one, 2, "three, 3"
READ a$, b%, c$: PRINT a$;"/";b%;"/";c$
RESTORE: READ a$: PRINT a$
GOSUB 1000: ON 2 GOTO 900,910
900 PRINT "bad"
910 PRINT "on goto"
FOR I=1 TO 2 STEP 0.25: PRINT ;I;" ";: NEXT: PRINT
test%=3: PROCl(test%): PRINT test%
PRINT "seed ";RND(-5);" "; : r%=RND(6): PRINT r%>=1 AND r%<=6
LEFT$(A$,1)="J": PRINT A$; TAB(20); "tab"; SPC(3); "spc"
PRINT 2^10, 2^-1, 1E3, 1E-3, 1.23456789, 100000000000, 0.1+0.2
END
1000 PRINT "in gosub": RETURN
DEF PROCl(RETURN x%): LOCAL y%: y%=x%*2: x%=y%: ENDPROC
