! 矩阵运算符：C = A + B、A - B、A * B、A * k、A .* B、A / B。
MATRIX A(2)(2) = ((1,2),(3,4))
MATRIX B(2)(2) = ((5,6),(7,8))
MATRIX D(2)(2) = ((1,0),(0,2))
MATRIX C(2)(2)
REAL add00, add01, add10, add11
REAL sub00, sub01, sub10, sub11
REAL mul00, mul01, mul10, mul11
REAL sc00, sc01, sc10, sc11
REAL ew00, ew01, ew10, ew11
REAL div00, div01, div10, div11
C = A + B
add00 = C(0)(0)
add01 = C(0)(1)
add10 = C(1)(0)
add11 = C(1)(1)
C = A - B
sub00 = C(0)(0)
sub01 = C(0)(1)
sub10 = C(1)(0)
sub11 = C(1)(1)
C = A * B
mul00 = C(0)(0)
mul01 = C(0)(1)
mul10 = C(1)(0)
mul11 = C(1)(1)
C = A * 2
sc00 = C(0)(0)
sc01 = C(0)(1)
sc10 = C(1)(0)
sc11 = C(1)(1)
C = A .* B
ew00 = C(0)(0)
ew01 = C(0)(1)
ew10 = C(1)(0)
ew11 = C(1)(1)
C = A / D
div00 = C(0)(0)
div01 = C(0)(1)
div10 = C(1)(0)
div11 = C(1)(1)
STOP
