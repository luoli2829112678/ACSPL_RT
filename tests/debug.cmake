set(commands "${CMAKE_CURRENT_BINARY_DIR}/debug-commands.txt")
set(invalid "${CMAKE_CURRENT_BINARY_DIR}/invalid.prg")
file(WRITE "${commands}" "break 7\ncontinue\nprint sample\nset ready 1\nset gain 3\nset feedback 4\ncontinue\nwhere\nstep\ncontinue\nvars\nquit\n")
execute_process(COMMAND "${CLI}" debug "${ROOT}/tests/demo.prg"
    INPUT_FILE "${commands}" OUTPUT_VARIABLE trace ERROR_VARIABLE errors
    RESULT_VARIABLE result TIMEOUT 10)
if(NOT result EQUAL 0 OR NOT trace MATCHES "line=4 WAITING"
   OR NOT trace MATCHES "SAMPLE=1"
   OR NOT trace MATCHES "breakpoint at line 7"
   OR NOT trace MATCHES "next 7:1"
   OR NOT trace MATCHES "PTP axis=0 target=14"
   OR NOT trace MATCHES "line=9 DONE")
    message(FATAL_ERROR "Debugger failed (${result})\n${trace}\n${errors}")
endif()

execute_process(COMMAND "${CLI}" run "${ROOT}/tests/runtime.prg" --set ready=2
    OUTPUT_VARIABLE trace ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 10)
if(NOT result EQUAL 1 OR NOT trace MATCHES "line=18 FAULT: division by zero")
    message(FATAL_ERROR "Runtime fault failed (${result})\n${trace}\n${errors}")
endif()

file(WRITE "${commands}" "break 4\ncontinue\ncontinue\nprint count\nstep\nprint count\nset ready 1\nstep\ncontinue\nquit\n")
execute_process(COMMAND "${CLI}" debug "${ROOT}/tests/block_demo.prg"
    INPUT_FILE "${commands}" OUTPUT_VARIABLE trace ERROR_VARIABLE errors
    RESULT_VARIABLE result TIMEOUT 10)
string(REGEX MATCHALL "COUNT=1" counts "${trace}")
list(LENGTH counts count_checks)
if(NOT result EQUAL 0 OR NOT count_checks EQUAL 2 OR NOT trace MATCHES "breakpoint at line 4"
   OR NOT trace MATCHES "line=4 RUNNING PTP axis=0 target=14"
   OR NOT trace MATCHES "line=9 DONE")
    message(FATAL_ERROR "BLOCK debug failed (${result})\n${trace}\n${errors}")
endif()

file(WRITE "${invalid}" "INT x\nBLOCK\nx=x+1\nx=x+1\nEND\n")
execute_process(COMMAND "${CLI}" check "${invalid}" --max-line-tokens 9
    OUTPUT_VARIABLE trace ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 10)
if(NOT result EQUAL 1 OR NOT errors MATCHES "line 4: BLOCK exceeds configured token budget")
    message(FATAL_ERROR "BLOCK budget failed (${result})\n${trace}\n${errors}")
endif()

file(WRITE "${invalid}" "INT x\nIF x\nx = 1\n")
execute_process(COMMAND "${CLI}" check "${invalid}"
    OUTPUT_VARIABLE trace ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 10)
if(NOT result EQUAL 1 OR NOT errors MATCHES "line 2: unclosed block")
    message(FATAL_ERROR "Checker failed (${result})\n${trace}\n${errors}")
endif()
