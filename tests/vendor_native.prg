INT count, mode, ready, flag, aliasValue = 1
REAL source(3) = (2, 5, 8), copyOfSource(3), result
MATRIX leftMatrix(2)(2) = ((1, 2), (3, 4)), outputMatrix(2)(2)
REAL FASTCALL combine(REAL first, REAL second);
VOID FASTCALL bump(INT REF first, REAL amount, INT REF second);
BLOCK
    COPY(source, copyOfSource)
    LOOP 2
        SWITCH count
        CASE 0: count = MAXI(copyOfSource)
        END
        DEFAULT: count = count + 3
        END
        END
    END
    IF count = 5
        MATRIXTRANS(leftMatrix, outputMatrix)
    END
    IF count = 5 mode = 1; END
END
result = combine(outputMatrix(0)(1), AVG(copyOfSource)); bump(aliasValue, 2.4, aliasValue)
TILL ready, 2
PTP/r/v 2, result, 20
STOP
ON flag
    mode = mode + 10
RET
REAL FASTCALL combine(REAL first, REAL second){
    REAL sum = first + second
    IF sum > 0 RET sum END
    RET 0
}
VOID FASTCALL bump(INT REF a, REAL delta, INT REF b){
    a = a + delta
    b = a + b
    RET
}
