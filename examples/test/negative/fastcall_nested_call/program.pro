! fastcall nested
INT g(INT x)
INT FASTCALL F(INT x);
INT result
result = F(1)
STOP
INT FASTCALL F(INT x) {
    RET g(x)
}
INT g(INT x) {
    RET x + 1
}
