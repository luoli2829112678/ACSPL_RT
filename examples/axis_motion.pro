REAL actual_pos, reference_pos,aaa
aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;aaa = aaa+1;
actual_pos = FPOS(0)
reference_pos = RPOS(0)
! 使能 0 号轴，比较相对 PTP 和带或不带指定速度的 SPTP。
ENABLE 0
PTP/r/v 0, 100, 20
SPTP 0, 100
SPTP/v (0,1), 100, 200, 20
STOP
