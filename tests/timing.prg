! 从程序起点运行至 STOP，记录每次原生周期调用。
INT n, ready,nested
REAL x, a, b, c
a = 4; b = 2; c = 6 ! 声明在前一行，这里设置测试初值。
n = n + 1
x = (a + b) * (c - b) / a
IF a > b
x = x + 1
END
WHILE a < b
x = 999
END
TILL ready
PTP 0, x
x = a + b; x = x * c; n = n + 1
BLOCK
    x = a + b
    x = x * c
    n = n + 1
END

n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1;n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1; n=n+1;
STOP
