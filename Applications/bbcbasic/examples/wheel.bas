REM A wheel of coloured balls that turns
REM From the examples of BBCSDL by R. T. Russell. Altered for the PicoCalc:
REM 12 balls, as there are 16 colours, the size of its screen, a key stops it
MODE 8:OFF:ORIGIN 640,640
m1%=480
FOR n%=0 TO 11:PROCbow(n%+1,128*n%):NEXT
*REFRESH OFF
REPEAT
  CLS
  t%=(t%+2) MOD 360
  FOR n%=0 TO 11
    a%=30*n%+t%
    x1%=m1%*SINRAD(a%)
    y1%=m1%*COSRAD(a%)
    GCOL n%+1:CIRCLE FILL x1%,y1%,110
  NEXT
  *REFRESH
UNTIL INKEY(2)<>-1
*REFRESH ON
ON
END
:
DEFPROCbow(C%,N%)
CASE N% DIV 256 OF
  WHEN 0: r%=255:g%=N% MOD 256:b%=0
  WHEN 1: r%=255-(N% MOD 256):g%=255:b%=0
  WHEN 2: r%=0:g%=255:b%=N% MOD 256
  WHEN 3: r%=0:g%=255-(N% MOD 256):b%=255
  WHEN 4: r%=N% MOD 256:g%=0:b%=255
  WHEN 5: r%=255:g%=0:b%=255-(N% MOD 256)
ENDCASE
COLOUR C%,r%,g%,b%
ENDPROC
