! 轴控打印入口示例。各运动开关和位置参数会原样传给宿主。
AXISDEF X = 0, Y = 2, Z = 3
INT axes(2) = (X, Y)
INT pointRows = 2, pointCount = 3
GLOBAL REAL samples(2)(4)
REAL position, rail(4), planeMap(3)(2)
ENABLE Y
ENABLE (X, Y)
FCLEAR
FCLEAR ALL
SS1RESET Y
SS1RESET/f X
SET RPOS(Y) = 12.5
CONNECT RPOS(Y) = aPoS1  +  (1/0)
DEPENDS Y, (X,Y)
MASTER MPOS0 = 5*rVel(1) + mark (2); SLAVE/pt X, -500,500
PTP/r/v Y, 7, 20
PTP/w axes, 10, 15
GO ALL
JOG/v (X, Y), 6, -+
samples(0)(0) = 11; samples(1)(1) = 21; samples(1)(2) = 22
rail(0) = 15; rail(1) = 25
planeMap(0)(0) = 1; planeMap(1)(1) = 1; planeMap(2)(1) = 2.5
MPTP/w (X,Y)
MPOINT axes, samples, pointCount
MPOINT (X,Y), samples(pointRows, 2)
ENDS (X,Y)
MPTP/w X
MPOINT X, rail, 2
ENDS X
GROUP (X,Y,Z)
MSEG (X,Y), 0,0
PROJECTION (X,Y,Z), planeMap
ENDS (X,Y)
XSEG/v/f/j/a/d/g/q/b/s (X,Y), 0,0, 100,30,20,0.5,15,0.25,50, 1,1,0.25, 0,1,1, 50
LINE/t (X,Y), 4,5,6
ENDS (X,Y)
BSEG (X,Y), 0,0, 100,20,10
LINE/m/a X, 1,2, 100,20
ARC1/s X, 1,2, 3,4, -, 5
ARC2/d X, 1,2, -3, 4
ENDS (X,Y)
SPATH/g (X,Y), 0,0
SEGMENT (X,Y), 10,15
ENDS (X,Y)
HALT/e (X, Y)
DISABLEALL
position = FPOS2 + MARK1
TILL ^AST(Y).#MOVE, 10
STOP
