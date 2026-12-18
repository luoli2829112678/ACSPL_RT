! GLOBAL 数值和字符串：同名同类型声明在多个 Buffer 之间共享存储。
GLOBAL INT sharedCounter
GLOBAL STRING state(16)
INT stateOk
sharedCounter = sharedCounter + 1
state = "ok"
stateOk = (state = "ok")
STOP
