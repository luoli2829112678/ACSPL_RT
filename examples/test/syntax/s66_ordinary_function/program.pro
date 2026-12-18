! 普通跨周期脚本函数：twice 先声明，函数体内 WAIT 1 后返回 n * 2。
INT twice(INT n)
INT result
result = twice(3)
STOP
INT twice(INT n) {
    WAIT 1
    RET n * 2
}
