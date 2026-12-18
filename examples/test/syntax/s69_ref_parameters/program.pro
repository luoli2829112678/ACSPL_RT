! REF 引用参数：bump 引用修改 x；FASTCALL DoubleInPlace 引用修改 y。
VOID bump(INT REF n)
INT FASTCALL DoubleInPlace(INT REF value);
INT x = 1
INT y = 5
INT doubled
bump(x)
doubled = DoubleInPlace(y)
STOP
VOID bump(INT REF n) {
    n = n + 1
    RET
}
INT FASTCALL DoubleInPlace(INT REF value) {
    value = value * 2
    RET value
}
