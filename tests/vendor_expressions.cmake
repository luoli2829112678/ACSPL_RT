set(program "${CMAKE_CURRENT_BINARY_DIR}/vendor_expressions.prg")
file(WRITE "${program}" [=[
INT CONST Flag = 1 << 1
INT word, selected, code, report, original, rounded, shifted, equal, score, nested, dims, counted, index
REAL remainder
STRING title(16) = "Take!", parts(4)(3) = ("on", "me", "")
MATRIX samples(1 + 1)(Flag + 1) = ((1, 2, 3), (4, 5, 6))
STRUCT Cell {
    INT flags = 1
    INT readings(2) = (3, 4)
    STRING name(5) = "One!"
}
STRUCT Rack {
    Cell cell(2)
}
Rack shelf(2)
word = 0b0010 | 0x10
word.Flag = 1
word.#MOVE = 2
word.(1 + 3) = 0
word.31 = 1
selected = word.0x1 + word.31 + word.#MOVE + word.Flag
code = 'a' + '!'
remainder = 5.5 % 2
shifted = -4 >> 1
rounded = 1.7
original = rounded++
rounded++
shelf(1).cell(0).flags.31 = 1
report = (1 + 2 << 2) ~ 4 & 0xF
report = report + shelf(1).cell(0).flags.31 + shelf(0).cell(1).readings(1)
shelf(1).cell(1).name = "Two!"
parts(2) = shelf(0).cell(1).name
equal = parts(2) = "One!"
title = title + " " + (parts(0) + " " + parts(1))
score = 7 + (parts(parts(1) <> "me") = "on")
dims = samples.DIM1 * samples.DIM2 + samples(1)(2)
IF rounded = 0 nested = -10; ELSEIF rounded = 4 nested = 1; ELSE nested = -20; END; nested = nested + 1
BLOCK
    IF nested = 2
        IF score = 8 nested = 30; ELSE nested = -40; END
        TILL nested = 30, 1
    ELSE
        nested = -50
    END
    nested = nested + 1
END
BLOCK
    LOOP 0
        counted = -100
    END
    LOOP 2
        index = 0
        WHILE index < 3
            SWITCH index
            CASE 0: counted = counted + 1
            CASE 1: counted = counted + 2
            END
            DEFAULT: counted = counted + 4
            END
            END
            index++
        END
    END
END
STOP
]=])
execute_process(COMMAND "${CLI}" run "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "ACSPL expression fixture failed: ${error}\n${output}")
endif()
foreach(expected IN ITEMS
    "WORD=-2147483610" "SELECTED=4" "CODE=130" "REPORT=13" "ORIGINAL=2" "ROUNDED=4"
    "SHIFTED=-2" "EQUAL=1" "SCORE=8" "REMAINDER=1.5" "TITLE=\"Take! on me\"" "NESTED=31" "DIMS=12"
    "COUNTED=18")
    string(FIND "${output}" "${expected}\n" found)
    if(found LESS 0)
        message(FATAL_ERROR "Missing ${expected} in ACSPL output:\n${output}")
    endif()
endforeach()

file(WRITE "${program}" [=[
STRING title(4) = "safe"
title = title + "!"
STOP
]=])
execute_process(COMMAND "${CLI}" run "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT output MATCHES "STRING assignment exceeds declared length"
    OR NOT output MATCHES "TITLE=\"safe\"")
    message(FATAL_ERROR "Expected a STRING length fault without changing TITLE:\n${error}\n${output}")
endif()
