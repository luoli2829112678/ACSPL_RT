! 成员方法、整结构引用、标量引用、跨周期嵌套返回。
STRUCT Counter {
    INT value
    REAL samples(2)
    VOID addValue(INT delta) {
        value = value + delta
        RET
    }
    REAL total()
}
REAL Counter::total() {
    RET value + samples(1)
}
VOID collect(Counter target, INT REF n)
REAL compute(Counter item)
Counter meter
INT count
REAL result
meter.addValue(2)
collect(meter, count)
result = compute(meter) + meter.total()
DISP "result=%g count=%d", result, count
STOP
VOID collect(Counter target, INT REF n) {
    LOOP 2
        n = n + 1
        target.addValue(n)
        WAIT 1
    END
    target.samples(1) = 0.5
    RET
}
REAL compute(Counter item) {
    REAL factor = 2
    TILL item.value >= 5
    RET item.total() * factor
}
