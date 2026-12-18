! 清零局部变量：phase=0 设置局部/共享值，phase=1 读取局部数组。
GLOBAL INT shared
INT localValue
INT phase
REAL arr(2)
INT result
IF phase = 0
    localValue = 5
    shared = shared + 5
    arr(0) = 7
    phase = 1
    STOP
END
result = arr(0)
STOP
