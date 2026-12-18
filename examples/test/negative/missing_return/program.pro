! missing return
INT f()
INT result
result = f()
STOP
INT f() {
    IF 0
        RET 1
    END
}
