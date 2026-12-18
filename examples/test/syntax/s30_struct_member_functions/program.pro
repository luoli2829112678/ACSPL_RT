! STRUCT 成员函数与整结构传递：类型内定义 bump()，调用后 value 加 1。
STRUCT Box {
    INT value
    VOID bump() {
        value = value + 1
        RET
    }
}
Box b
INT readback
b.bump()
readback = b.value
STOP
