! FASTCALL 声明、定义与调用：Twice 在当前周期内返回 n * 2。
INT result
INT FASTCALL Twice(INT x);
result = Twice(3)
STOP
INT FASTCALL Twice(INT x) {
    RET x * 2
}
