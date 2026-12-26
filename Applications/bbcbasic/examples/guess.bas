REM Guess the number. Start it with: bbcbasic guess.bas
REPEAT
  secret% = RND(100)
  tries% = 0
  PRINT "I have a number from 1 to 100."
  REPEAT
    INPUT "Your guess"; guess%
    tries% += 1
    CASE TRUE OF
      WHEN guess% < secret%: PRINT "Too low"
      WHEN guess% > secret%: PRINT "Too high"
      OTHERWISE PRINT "Right, in "; tries%; " tries!"
    ENDCASE
  UNTIL guess% = secret%
  PRINT "Again (Y/N)? ";
  REPEAT: K$ = GET$: UNTIL INSTR("YyNn", K$)
  PRINT K$
UNTIL INSTR("Nn", K$)
END
