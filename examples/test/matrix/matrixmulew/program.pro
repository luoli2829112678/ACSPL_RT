! 矩阵运算 MATRIXMULEW：矩阵对应元素相乘。
MATRIX A(2)(2) = ((1,2),(3,4))
MATRIX B(2)(2) = ((5,6),(7,8))
MATRIX C(2)(2)
REAL c00, c01, c10, c11
MATRIXMULEW(A,B,C)
c00 = C(0)(0)
c01 = C(0)(1)
c10 = C(1)(0)
c11 = C(1)(1)
STOP
