! PST：运行中的 Buffer 状态字为 0x03；#DEBUG 保持 0，未知编号读 0。
INT mask, compiled, run, suspend, debug, missing
mask = PST(0)
compiled = PST(0).#COMPILED
run = PST(0).#RUN
suspend = PST(0).#SUSPEND
debug = PST(0).#DEBUG
missing = PST(99)
STOP
