REM Munching squares: an attractive pattern resulting simply from the
REM exclusive-or function of the horizontal and vertical coordinates.
REM From the examples of BBCSDL by R. T. Russell. Altered for the PicoCalc:
REM 16 colours, the size of its screen, and a key stops it
MODE 8 : OFF
FOR C% = 0 TO 15
  B% = C% * 17
  COLOUR C%, B%, B%>>1, 255-B%
NEXT
ORIGIN 128,128
FOR X% = 0 TO 255
  FOR Y% = 0 TO 255
    GCOL (X% EOR Y%) DIV 16
    PLOT 4*X%, 4*Y%
  NEXT
  IF INKEY(0) <> -1 X% = 255
NEXT
K = GET
ON
