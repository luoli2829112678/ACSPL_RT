! 原生 C 接口：TIME、WAIT 使用宿主时钟。
REAL startTime, endTime
INT ready
startTime = TIME
WAIT 10
endTime = TIME
ready = 1
STOP
