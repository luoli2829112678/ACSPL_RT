! 相同三条赋值，先分三行执行，再用 BLOCK 合并到一个周期。
INT normal, grouped, after_block
normal = 1
normal = normal + 2
normal = normal * 4
BLOCK
    grouped = 1
    grouped = grouped + 2
    grouped = grouped * 4
END
after_block = grouped + 1
STOP
