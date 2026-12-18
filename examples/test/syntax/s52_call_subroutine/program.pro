! CALL 与子程序 RET：AddOne 调用 AddTwo，返回后主程序再执行同一行的 n = n + 2。
INT n
CALL AddOne; n = n + 2
STOP
AddOne:
n++
CALL AddTwo
RET
AddTwo:
n = n + 2
RET
