! 编译期初值：标量初值、二维数组初值和字符串初值。
INT mode = 2
REAL values(2)(2) = ((1,2),(3,4))
STRING title(8) = "Ready"
INT corner, titleOk
corner = values(1)(0)
titleOk = (title = "Ready")
STOP
