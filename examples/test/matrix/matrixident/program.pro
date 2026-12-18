! 矩阵运算 MATRIXIDENT：方阵 C 就地改写为单位矩阵。
MATRIX C(2)(2)
REAL c00, c01, c10, c11
MATRIXIDENT(C)
c00 = C(0)(0)
c01 = C(0)(1)
c10 = C(1)(0)
c11 = C(1)(1)
STOP
