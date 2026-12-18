! ON 与自动例程 RET：STOP 位于 ON 之前，主程序结束后 ON 依然响应。
INT ready, count
STOP
ON ready = 1
    count++
RET
