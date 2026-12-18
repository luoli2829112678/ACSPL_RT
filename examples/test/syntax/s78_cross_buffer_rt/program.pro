! 跨 Buffer 源码与原生上下文边界：0 号 Buffer 递增共享计数。
GLOBAL INT sharedCounter
sharedCounter = sharedCounter + 1
STOP
