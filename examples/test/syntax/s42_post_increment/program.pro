! INT 后置自增：标量、数组元素和结构体字段都先取旧值再自增。
STRUCT Pair {
    INT value
}
INT counter = 2, before
INT arr(2)
INT beforeArr, afterArr
Pair p
INT beforeField, afterField
before = counter++
counter++
arr(0) = 5
beforeArr = arr(0)++
afterArr = arr(0)
p.value = 9
beforeField = p.value++
afterField = p.value
STOP
