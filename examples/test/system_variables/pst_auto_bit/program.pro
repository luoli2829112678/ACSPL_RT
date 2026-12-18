! PST #AUTO 位：ON 自动例程包含 WAIT，使 #AUTO 在执行期间保持置位。
INT ready, count
STOP
ON ready = 1
    WAIT 5
    count++
RET
