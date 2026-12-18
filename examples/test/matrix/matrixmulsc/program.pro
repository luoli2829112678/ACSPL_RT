! 矩阵运算 MATRIXMULSC：矩阵按标量缩放。
MATRIX A(2)(2) = ((1,2),(3,4))
MATRIX C(2)(2)
REAL c00, c01, c10, c11
MATRIXMULSC(A,3,C)
c00 = C(0)(0)
c01 = C(0)(1)
c10 = C(1)(0)
c11 = C(1)(1)
STOP
