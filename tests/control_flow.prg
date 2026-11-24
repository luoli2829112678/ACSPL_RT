! 同时覆盖真 IF、假 IF 的 ELSE，以及实际进入和退出的 WHILE。
INT n, hits, ready, delay_ms, branch
REAL value
IF 1
    hits = 1
ELSE
    hits = 900
END
WHILE n < 3
    n = n + 1
    hits = hits + 1
END
IF n < 0
    hits = 999
ELSE
    hits = hits + 8
END
IF 0
    branch = 99
ELSEIF n = 3
    branch = 7
ELSEIF 1 / (n - 3)
    branch = 88
ELSE
    branch = 77
END
value = MAX2(SQUARE(3), SQRT(16)) + ABS(-5)
hits = hits + 1; TILL ready
delay_ms = 2
hits = hits + 100; WAIT delay_ms; hits = hits + 1000
STOP
