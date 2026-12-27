REM Lines, balls and colours. Start it with: bbcbasic shapes.bas
REM A key goes on to the next one
MODE 8
FOR A = 0 TO 1279 STEP 32
  GCOL 0, 9 + A DIV 32 MOD 7
  LINE A, 0, 1279, A
  LINE 1279 - A, 1279, 0, 1279 - A
NEXT
GCOL 0, 15: MOVE 440, 660: VDU 5: PRINT "BBC BASIC": VDU 4
K = GET
CLS
FOR N = 1 TO 60
  GCOL 0, RND(15)
  CIRCLE FILL RND(1280), RND(1280), 20 + RND(150)
NEXT
K = GET
REM A ball that moves. *REFRESH shows it when the picture is ready
MODE 1
*REFRESH OFF
X = 200: Y = 900: DX = 12: DY = 0
GCOL 0, 2: RECTANGLE FILL 0, 0, 1280, 60
REPEAT
  GCOL 0, 0: CIRCLE FILL X, Y, 50
  DY -= 2: X += DX: Y += DY
  IF X < 60 OR X > 1220 DX = -DX
  IF Y < 114 Y = 114: DY = 48
  GCOL 0, 1: CIRCLE FILL X, Y, 50
  *REFRESH
UNTIL INKEY(2) <> -1
*REFRESH ON
MODE 7
