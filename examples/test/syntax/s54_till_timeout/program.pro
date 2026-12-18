! TILL 条件等待及超时：条件一直为假，20 ms 后超时继续。
INT ready
REAL elapsed
TILL ready = 1, 20
elapsed = TIME
STOP
