! recursion
INT f(INT n)
INT result
result = f(1)
STOP
INT f(INT n) {
    RET f(n - 1)
}
