! STRUCT 数组与嵌套数组：Row 数组的第二项、其中 part 的第一项。
STRUCT Cell {
    INT value
}
STRUCT Row {
    Cell part(2)
}
Row items(2)
INT readback
items(1).part(0).value = 5
readback = items(1).part(0).value
STOP
