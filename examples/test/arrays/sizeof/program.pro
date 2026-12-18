! SIZEOF：元素总数、行数和列数；一维数组为 1 行。
REAL a(2)(3)
REAL v(5)
INT total, columns, rows, vtotal, vcolumns, vrows
total = SIZEOF(a)
columns = SIZEOF(a,1)
rows = SIZEOF(a,2)
vtotal = SIZEOF(v)
vcolumns = SIZEOF(v,1)
vrows = SIZEOF(v,2)
STOP
