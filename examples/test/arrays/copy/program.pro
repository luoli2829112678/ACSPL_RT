! COPY：整数组、一维区域和二维区域拷贝。
INT s(4) = (10,20,30,40)
INT d(4) = (0,0,0,0)
INT full(4) = (0,0,0,0)
REAL src(2)(3) = ((1,2,3),(4,5,6))
REAL dst(2)(3) = ((0,0,0),(0,0,0))
INT d0, d1, d2, d3
INT f0, f1, f2, f3
REAL c00, c01, c02, c10, c11, c12
COPY(s,d,1,2,0,1)
d0 = d(0)
d1 = d(1)
d2 = d(2)
d3 = d(3)
COPY(s,full)
f0 = full(0)
f1 = full(1)
f2 = full(2)
f3 = full(3)
COPY(src,dst,0,1,1,2,0,1,1,2)
c00 = dst(0)(0)
c01 = dst(0)(1)
c02 = dst(0)(2)
c10 = dst(1)(0)
c11 = dst(1)(1)
c12 = dst(1)(2)
STOP
