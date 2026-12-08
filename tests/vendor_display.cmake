set(program "${CMAKE_CURRENT_BINARY_DIR}/vendor_display.prg")
file(WRITE "${program}" [=[
INT code = 0xA1D
REAL small = 0.5
STRING title(8) = "Ready"
DISP "label=", code, "/", title
DISP "hex=%04X int=%5i fixed=%.2f exp=%.3e word=%s!", code, -4, small, small, title
DISP "zero=%05i min=%8.5d compact=%G char=%c", -12, 12, 1e9, 'A'
DISP "tabs\t\x41=%i%%", 55
DISP "no-eol\s"; DISP "joined"
DISP "string=", title + " %n"
DISP "equal=%i", title = "Ready"
STOP
]=])
execute_process(COMMAND "${CLI}" run "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "DISP fixture failed:\n${error}\n${output}")
endif()
foreach(expected IN ITEMS
    "label=2589/Ready" "hex=0A1D int=   -4 fixed=0.50 exp=5.000e-001 word=Ready!"
    "zero=-0012 min=   00012 compact=1E+009 char=A" "tabs\tA=55%" "no-eoljoined"
    "string=Ready %n" "equal=1")
    string(FIND "${output}" "${expected}\n" found)
    if(found LESS 0)
        message(FATAL_ERROR "Missing DISP output ${expected}:\n${output}")
    endif()
endforeach()

set(program "${CMAKE_CURRENT_BINARY_DIR}/vendor_display_bad_format.prg")
file(WRITE "${program}" [=[DISP "%n", 1
STOP
]=])
execute_process(COMMAND "${CLI}" check "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "unsupported DISP format specifier")
    message(FATAL_ERROR "Expected a DISP compile-time format error:\n${error}\n${output}")
endif()

set(program "${CMAKE_CURRENT_BINARY_DIR}/vendor_display_bad_function.prg")
foreach(argument IN ITEMS "f()" "items(f())" "(items(f()) = \"x\")")
    file(WRITE "${program}" "STRING items(4)(2)\nINT FASTCALL f();\nDISP ${argument}\nSTOP\n")
    execute_process(COMMAND "${CLI}" check "${program}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(result EQUAL 0 OR NOT error MATCHES "DISP cannot call a user-defined function")
        message(FATAL_ERROR "Expected DISP to reject a user-defined function:\n${error}\n${output}")
    endif()
endforeach()
