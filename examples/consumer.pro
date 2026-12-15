INT running, compiled, suspended
REAL received
running = PST(0).#RUN
compiled = PST(0).#COMPILED
suspended = PST(0).#SUSPEND
TILL count >= 3
IF message = "ok"
    received = samples(FeedAxis) + current.value
END
STOP
