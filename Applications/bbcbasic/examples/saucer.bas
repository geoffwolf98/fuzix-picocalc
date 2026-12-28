REM A Flying Saucer ?
REM A simple but effective 3D drawing
REM From the examples of BBCSDL by R. T. Russell. Altered for the PicoCalc:
REM the size of its screen, and a key at the end
MODE 8:ORIGIN 640,640:XS=4:YS=2
GCOL 14:OFF
A=640:B=A*A:C=512
FOR X=0 TO A STEP XS:S=X*X:P=SQR(B-S)
  FOR I=-P TO P STEP 6*YS
    R=SQR(S+I*I)/A
    Q=(R-1)*SIN(24*R)
    Y=INT(I/3+Q*C)
    IF I=-P M=Y:N=Y
    IF Y>M M=Y
    IF Y<N N=Y
    IF M=Y OR N=Y PLOT 69,-X,Y:PLOT 69,X,Y
  NEXT
NEXT
K=GET
ON
