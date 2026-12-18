! 原生 C 接口：单轴 PTP、INTERRUPT 和 ON 自动例程。
INT ready, count
PTP/r/v 2, 7, 20
INTERRUPT; INTERRUPT
STOP
ON ready = 1
    count++
RET
