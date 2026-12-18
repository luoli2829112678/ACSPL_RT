! fastcall loop
INT FASTCALL F(INT x);
INT result
result = F(1)
STOP
INT FASTCALL F(INT x) {
    LOOP 2
        x = x + 1
    END
    RET x
}
