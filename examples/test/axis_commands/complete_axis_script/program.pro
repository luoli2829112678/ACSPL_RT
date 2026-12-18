! 完整轴控脚本：读取反馈、计算位移、使能并按条件提交相对 PTP。
AXISDEF Feed = 0
INT count
REAL feedback, travel
feedback = FPOS(Feed)
travel = ABS(-7)
IF count = 0
    ENABLE Feed
    PTP/r/v Feed, travel, 20
    count++
END
STOP
