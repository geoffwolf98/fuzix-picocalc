REM Every function that gives a number or text, against what is known
DIM a(3),a$(1):a()=1,2,3,4:a$()="ab","cdef"
bad%=0:n%=0
REPEAT
  READ e$,w$
  IF e$<>"" THEN
    n%+=1:g$=FNval(e$)
    IF g$<>w$ PRINT e$;" is ";g$;", not ";w$:bad%+=1
  ENDIF
UNTIL e$=""
PRINT ;n%;" sums, ";bad%;" wrong"
END
DEF FNval(e$)
ON ERROR LOCAL =REPORT$
IF INSTR(e$,"$")=0 OR LEFT$(e$,3)="SUM" =STR$(EVAL(e$))
=EVAL(e$)
DEF FNint(x):LOCAL i%:i%=x:=i%
DEF FNwide(x):LOCAL i%%:i%%=x:=i%%
DATA "INT(3.7)","3","INT(-3.7)","-4","INT(3)","3","INT(300.5)","300"
DATA "INT(0.999)","0","INT(-0.5)","-1","INT(2.5E9)","2.5E9","INT(4294967296.75)-4294967296","0"
DATA "INT(1E30)","1E30","INT(7/2)","3","ABS(-5)","5","ABS(-5.5)","5.5"
DATA "ABS(5)","5","ABS(-3000000000)","3E9","ABS(-5000000000000)-5000000000000","0","SGN(-2.5)","-1"
DATA "SGN(0)","0","SGN(9)","1","SQR(2)","1.41421356","SQR(1E20)","1E10"
DATA "PI","3.14159265","SIN(1)","0.841470985","COS(1)","0.540302306","TAN(1)","1.55740772"
DATA "ASN(0.5)","0.523598776","ACS(0.5)","1.04719755","ATN(1)","0.785398163","SIN(-4)","0.756802495"
DATA "COS(100)","0.862318872","SINRAD(30)","0.5","EXP(1)","2.71828183","EXP(-3)","0.0497870684"
DATA "LN(10)","2.30258509","LOG(1000)","3","LOG(2)","0.301029996","DEG(PI)","180"
DATA "RAD(180)","3.14159265","2^10","1024","2^0.5","1.41421356","2^-1","0.5"
DATA "(-2)^3","-8","10^15","1E15","7 DIV 2","3","-7 DIV 2","-3"
DATA "7 MOD 4","3","-7 MOD 4","-3","7.9 DIV 2.9","3","1/3","0.333333333"
DATA "1E10/3","3.33333333E9","5000000000 DIV 3-1666666666","0","5000000000 MOD 7","2","5000000000*3-15000000000","0"
DATA "0.1+0.2","0.3","5-7.5","-2.5","12 AND 10","8","12 OR 3","15"
DATA "12 EOR 10","6","NOT 0","-1","1<<4","16","256>>4","16"
DATA "-16>>2","-4","-16>>>28","15","3=3","-1","3<>3","0"
DATA "2>1","-1","2<=1","0","&FF","255","%1011","11"
DATA "VAL(""12.5"")","12.5","VAL(""-3E2"")","-300","VAL(""12ab"")","12","VAL(""x"")","0"
DATA "LEN(""hello"")","5","ASC(""A"")","65","ASC("""")","-1","INSTR(""hello"",""l"")","3"
DATA "INSTR(""hello"",""l"",4)","4","INSTR(""hello"",""z"")","0","CHR$(66)","B","LEFT$(""hello"",2)","he"
DATA "RIGHT$(""hello"",2)","lo","MID$(""hello"",2,3)","ell","MID$(""hello"",4)","lo","STRING$(3,""ab"")","ababab"
DATA "STR$(1.5)","1.5","STR$~255","FF","STR$(1E-5)","1E-5","STR$(-0.25)","-0.25"
DATA "LEFT$(""hello"")","hell","RIGHT$(""hello"")","o","STR$(INT(2.5*2))","5","STR$(123456789)","123456789"
DATA "STR$(100*1.1)","110","STR$(TIME>=0)","-1","STR$(RND(1)<1)","-1","STR$(RND(6)<7)","-1"
DATA "STR$(EVAL(""INT(9.9)""))","9","SUM(a())","10","SUMLEN(a$())","6","MOD(a())","5.47722558"
DATA "DIM(a(),1)","3","FNint(2.7)","2","FNwide(5000000000.5)-5E9","0","1/0","Division by zero"
DATA "SQR(-1)","Negative root","LN(0)","Logarithm range","ASN(2)","Number too big","1E300*1E300","Number too big"
DATA "INT(""a"")","Type mismatch","nosuch","No such variable"
DATA "",""
