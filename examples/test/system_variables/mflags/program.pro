! MFLAGS：按命名位、位号和整字写入，读取始终返回 0。
INT word, bit, named
MFLAGS(0).#DEFCON = 1
MFLAGS(1) = 7
word = MFLAGS(0)
bit = MFLAGS(0).17
named = MFLAGS0.#DEFCON
STOP
