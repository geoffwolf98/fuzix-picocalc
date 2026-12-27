REM A round in three parts, and some noises. Start it with: bbcbasic tune.bas
ENVELOPE 1, 1, 0, 0, 0, 0, 0, 0, 60, -4, -1, -3, 120, 80
ENVELOPE 2, 2, 8, -8, 0, 6, 6, 0, 126, -2, -2, -8, 126, 60
DIM P%(31), L%(31)
FOR N% = 0 TO 31: READ P%(N%), L%(N%): NEXT
REM Each part begins 16 beats after the one before
FOR T% = 0 TO 95
  FOR V% = 1 TO 3
    PROCpart(V%, T% - 16 * (V% - 1))
  NEXT
NEXT
REPEAT: WAIT 10: UNTIL ADVAL(-6) = 5 AND ADVAL(-7) = 5 AND ADVAL(-8) = 5
WAIT 100
PRINT "A siren"
SOUND 1, 2, 100, 60
PRINT "Waves"
FOR N% = 1 TO 3
  FOR A% = 1 TO 12: SOUND 0, -A%, 6, 2: NEXT
  FOR A% = 12 TO 1 STEP -1: SOUND 0, -A%, 6, 3: NEXT
NEXT
END

REM What one part does at a beat of the tune, if a note begins there
DEF PROCpart(V%, B%)
LOCAL N%, S%
IF B% < 0 OR B% > 63 THEN SOUND V%, 0, 0, 4: ENDPROC
FOR N% = 0 TO 31
  IF S% = B% THEN SOUND V%, 1, P%(N%), 4 * L%(N%)
  S% += L%(N%)
NEXT
ENDPROC

REM Frere Jacques: pitch and beats
DATA 101,2, 109,2, 117,2, 101,2, 101,2, 109,2, 117,2, 101,2
DATA 117,2, 121,2, 129,4, 117,2, 121,2, 129,4
DATA 129,1, 137,1, 129,1, 121,1, 117,2, 101,2
DATA 129,1, 137,1, 129,1, 121,1, 117,2, 101,2
DATA 101,2, 81,2, 101,4, 101,2, 81,2, 101,4
