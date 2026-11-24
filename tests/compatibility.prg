! 验证数组和结构体、嵌套子程序、时间、宿主中断及相对运动请求。
INT index, result, mode
REAL readings(2)(3), elapsed
STRUCT Sample {
    INT count
    REAL trace(2)
}
Sample meas
index = 1 + mode
CALL collect; result = result + 1
GOTO report
result = 999
report:
elapsed = TIME
PTP/r/v 2, meas.trace(1), 20
INTERRUPT; INTERRUPT
STOP
collect:
readings(index)(2) = 5
meas.trace(1) = readings(index)(2) + 2
CALL scale
RET
scale:
meas.count = meas.trace(1) * 2
result = meas.count
RET
