! IF 内含两层 WHILE，循环分支内再次混合 IF、WHILE 与函数调用。
INT outer, inner, bonus, outer_hits, inner_hits, bonus_hits
INT if_hits, elseif_hits, else_hits, total, completed

IF FUNdemo2(1) = 2
    WHILE outer < FUNdemo3(FUNdemo1(), 7)
        outer_hits = outer_hits + 1
        inner = 0
        WHILE inner < FUNdemo3(FUNdemo2(outer + 1), outer)
            inner_hits = inner_hits + 1
            IF inner = 0
                if_hits = if_hits + 1
                total = total + FUNdemo3(FUNdemo2(outer + 1), FUNdemo1())
                IF outer = 1
                    bonus = 0
                    WHILE FUNdemo3(2, bonus) > 0
                        bonus = bonus + 1
                        bonus_hits = bonus_hits + 1
                        total = total + FUNdemo3(FUNdemo1(), 5)
                    END
                ELSE
                    total = total + 1
                END
            ELSEIF FUNdemo2(inner) = 2
                elseif_hits = elseif_hits + 1
                total = total + FUNdemo2(outer + 1)
            ELSE
                else_hits = else_hits + 1
                total = total + FUNdemo3(FUNdemo1(), inner)
            END
            inner = inner + 1
        END
        outer = outer + 1
    END
END

! 命中首分支后不应计算后面的除零条件。
IF total = 29
    completed = 1
ELSEIF 1 / (total - 29)
    completed = -1
END
STOP
