! One call to ACSPL_RT per bus cycle
INT ready, sample
REAL gain, feedback, target
sample = sample + 1; TILL ready
target = gain * feedback + 2
IF target > 0
PTP 0, target
END
STOP
