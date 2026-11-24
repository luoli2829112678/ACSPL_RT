! 测试无参数、单参数、双参数和嵌套调用。
INT zero_input, one_input, two_inputs, nested
FUNdemo1()
zero_input = FUNdemo1()
one_input = FUNdemo2(7)
two_inputs = FUNdemo3(9, 4)
nested = FUNdemo3(FUNdemo2(9), FUNdemo1())
STOP
