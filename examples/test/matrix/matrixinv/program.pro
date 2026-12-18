! 矩阵运算 MATRIXINV：计算可逆方阵的逆。
MATRIX A(2)(2) = ((2,0),(0,4))
MATRIX C(2)(2)
REAL c00, c01, c10, c11
MATRIXINV(A,C)
c00 = C(0)(0)
c01 = C(0)(1)
c10 = C(1)(0)
c11 = C(1)(1)
STOP
