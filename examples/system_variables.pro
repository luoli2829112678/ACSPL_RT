! 默认桥接只打印，写入不影响下一次读取。
INT flags, digital, outputWord, state
REAL period, total
MFLAGS(0).#DEFCON = 1
MFLAGS0.#ENMOD = 0
flags = MFLAGS(0)
VEL(0) = 20
ACC(0) = 100
DEC(0) = 90
JERK(0) = 500
KDEC(0) = 300
total = VEL(0) + ACC(0) + DEC(0) + JERK(0) + KDEC0
digital = IN(0).3
OUT(0) = 4
OUT0.2 = 1
outputWord = OUT(0)
CTIME = 0.5
period = CTIME
state = PST(0)
STOP
