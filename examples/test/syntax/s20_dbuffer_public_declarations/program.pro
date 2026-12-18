! D-Buffer 公共声明区：普通 Buffer 使用 D-Buffer 中的 Counter 和 sharedCounter。
Counter scratch
INT localValue
scratch.value = 7
localValue = scratch.value
sharedCounter.value = scratch.value + nextValue()
STOP
