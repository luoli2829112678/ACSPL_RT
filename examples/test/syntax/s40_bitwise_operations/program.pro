! 按位与、或、异或及移位：二元 ~ 表示异或；右移保留符号。
INT mask, andValue, orValue, xorValue, shifted
mask = ((0x10 | 0b11) ~ 1) << 1
andValue = 6 & 3
orValue = 4 | 1
xorValue = 5 ~ 3
shifted = -8
shifted = shifted >> 1
STOP
