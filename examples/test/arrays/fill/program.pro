! FILL：一维区间、二维行区间和整数组填充；INT 目的按四舍五入转换。
INT a(3)
REAL b(2)(2)
REAL c(2)
INT a0, a1, a2
REAL b00, b10, b11, c0, c1
FILL(2.5,a,1,2)
a0 = a(0)
a1 = a(1)
a2 = a(2)
FILL(4.5,b,1,1,0,1)
b00 = b(0)(0)
b10 = b(1)(0)
b11 = b(1)(1)
FILL(7,c)
c0 = c(0)
c1 = c(1)
STOP
