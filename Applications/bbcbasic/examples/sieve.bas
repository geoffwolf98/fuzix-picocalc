REM How long does it take to find the prime numbers below 16384?
start% = TIME
DIM flag% 8190
FOR I% = 0 TO 8190: flag%?I% = 1: NEXT
count% = 0
FOR I% = 0 TO 8190
  IF flag%?I% THEN
    prime% = I% + I% + 3
    K% = I% + prime%
    WHILE K% <= 8190
      flag%?K% = 0
      K% += prime%
    ENDWHILE
    count% += 1
  ENDIF
NEXT
PRINT ;count%; " primes in "; (TIME - start%) / 100; " seconds"
END
