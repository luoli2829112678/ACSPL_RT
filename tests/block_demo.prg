! 前半块执行一次。TILL 解除后，剩余语句共用一个周期。
INT count, ready
REAL target
BLOCK
    count = count + 1
    TILL ready
    target = count * 14; PTP 0, target
END
STOP
