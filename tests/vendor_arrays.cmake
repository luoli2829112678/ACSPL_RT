set(program "${CMAKE_CURRENT_BINARY_DIR}/vendor_arrays.prg")
file(WRITE "${program}" [=[
REAL samples(4) = (3, -4, 7, 1), averageValue, shiftedOut, maximumValue
INT squares(2)(3) = ((1, 2, 3), (4, 5, 6)), slice(3), result(3)(2)
INT leastIndex, greatestIndex, shape, preserved
averageValue = AVG(samples)
maximumValue = MAX(samples, 0, 1) + MIN(squares, 1, 1, 1, 2)
leastIndex = MINI(samples)
greatestIndex = MAXI(squares, 1, 1, 0, 2)
shape = SIZEOF(squares) * 100 + SIZEOF(squares, 1) * 10 + SIZEOF(squares, 2)
shiftedOut = DSHIFT(samples, 20, 3)
FILL(-1.6, squares, 0, 0, 1, 2)
COPY(squares, result)
COPY(squares, squares, 0, 0, 0, 2, 1, 1, 0, 2)
FILL(9, slice, 1, 2)
preserved = squares(1)(1) * 100 + result(2)(1) * 10 + slice(2)
STOP
]=])
execute_process(COMMAND "${CLI}" run "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "ACSPL array fixture failed: ${error}\n${output}")
endif()
foreach(expected IN ITEMS "AVERAGEVALUE=1.75" "SHIFTEDOUT=3" "MAXIMUMVALUE=8" "LEASTINDEX=1"
    "GREATESTINDEX=2" "SHAPE=632" "PRESERVED=-131")
    string(FIND "${output}" "${expected}\n" found)
    if(found LESS 0)
        message(FATAL_ERROR "Missing ${expected} in ACSPL output:\n${output}")
    endif()
endforeach()

file(WRITE "${program}" [=[
INT source(2) = (11, 12), destination(1) = (7), preserved
preserved = destination(0)
COPY(source, destination)
STOP
]=])
execute_process(COMMAND "${CLI}" run "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 10)
if(NOT result EQUAL 1 OR NOT output MATCHES "line=3 FAULT: invalid array function"
    OR NOT output MATCHES "PRESERVED=7")
    message(FATAL_ERROR "Expected an array bounds fault:\n${error}\n${output}")
endif()
