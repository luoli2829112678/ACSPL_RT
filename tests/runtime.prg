INT x, ready
REAL y
BLOCK
    x = x + 1
    TILL ready
    y = -(2+3)*4/2; PTP 1,y
END
WHILE x < 3
x = x + 1
END
IF x = 3
y = y + 20
ELSE
y = 999
END
IF ready = 2
BLOCK
    y = y / (ready - 2)
END
END
STOP
