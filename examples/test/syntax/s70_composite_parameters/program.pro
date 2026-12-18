! 数组与复合形参：setBox 接收同类型 Box 实例，修改标量和数组字段。
STRUCT Box {
    INT value
    REAL data(2)
}
VOID setBox(Box obj)
Box b
INT value
REAL first
setBox(b)
value = b.value
first = b.data(0)
STOP
VOID setBox(Box obj) {
    obj.value = 5
    obj.data(0) = 1.5
    RET
}
