! SWITCH、CASE、DEFAULT：mode=1 进入 CASE 1；99 进入 DEFAULT。
INT mode = 1, result, other
SWITCH mode
CASE 1:
    result = 5
END
DEFAULT:
    result = 9
END
END
SWITCH 99
CASE 1:
    other = 5
END
DEFAULT:
    other = 9
END
END
STOP
