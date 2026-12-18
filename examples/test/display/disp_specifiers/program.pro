! 文本输出：常用格式说明符、宽度、精度和转义。
STRING title(16) = "100% ready"
DISP "d=%d i=%i u=%u x=%x X=%X", 42, -7, 42, 255, 255
DISP "e=%.2e E=%.2E f=%.2f g=%g G=%G", 1234.5, 1234.5, 12.5, 0.5, 1000000
DISP "c=%c s=[%s] pct=%%", 65, title
DISP "width=[%6.2f] zero=[%05d]", 3.5, 42
DISP "tab=[\t] slash=[\\] hex=[\x41]"
DISP title
DISP "no-newline\s"; DISP " tail"
STOP
