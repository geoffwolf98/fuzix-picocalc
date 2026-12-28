REM An interesting scarab pattern arising from the properties of sines and
REM cosines. It is exquisitely sensitive to numeric accuracy.
REM From the examples of BBCSDL by R. T. Russell. Altered for the PicoCalc:
REM 15 greys, fewer points, the size of its screen, and a key stops it
MODE 8
ORIGIN 640,340
OFF
FOR C% = 1 TO 15 : COLOUR C%, 17*C%, 17*C%, 17*C% : NEXT
Z% = 0
REPEAT
  z# += 3.14
  x# -= COS(z# * z#)
  y# -= SIN(z# * z#)
  GCOL 1 + Z% DIV 16 MOD 15
  PLOT 2*x#,2*y#
  PLOT -2*x#,2*y#
  Z% += 1
  IF Z% MOD 256 = 0 K = INKEY(0) ELSE K = -1
UNTIL Z% = 60000 OR K <> -1
K = GET
ON
