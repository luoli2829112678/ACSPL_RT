! STRUCT 实例与点号访问：meas.trace(1) 为第二个数组元素。
STRUCT Sample {
    REAL trace(2)
}
Sample meas
INT readback
meas.trace(1) = 7
readback = meas.trace(1)
STOP
