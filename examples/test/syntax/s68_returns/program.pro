! INT、REAL、VOID 返回和 RET：REAL 平均、INT 舍入、VOID 空 RET。
REAL result
REAL FASTCALL Average(REAL a, REAL b);
INT rounded
INT FASTCALL RoundToInt(REAL x);
VOID noop();
result = Average(1,3)
rounded = RoundToInt(2.5)
noop()
STOP
REAL FASTCALL Average(REAL a, REAL b) {
    RET (a + b) / 2
}
INT FASTCALL RoundToInt(REAL x) {
    RET x
}
VOID noop() {
    RET
}
