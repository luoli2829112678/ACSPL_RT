! 公共 Buffer 状态与 PST：查询被暂停的 0 号 Buffer 的位状态。
INT paused, running, compiled, missing
paused = PST(0).#SUSPEND
running = PST(0).#RUN
compiled = PST(0).#COMPILED
missing = PST(99)
STOP
