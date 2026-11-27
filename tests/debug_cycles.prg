INT count, ready
count = 1; PTP 0, count; INTERRUPT
BLOCK
    count = count + 1
    TILL ready
    WAIT 2
    count = count + 1
END
count = count + 10
STOP
