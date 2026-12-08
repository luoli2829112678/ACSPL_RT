execute_process(COMMAND "${CLI}" run "${ROOT}/tests/vendor_axis.prg"
    OUTPUT_VARIABLE trace ERROR_VARIABLE error RESULT_VARIABLE result TIMEOUT 10)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Axis script failed (${result})\n${trace}\n${error}")
endif()
foreach(expected IN ITEMS
    "ACSPL ENABLE axes=[2] args=[]"
    "ACSPL ENABLE axes=[0,2] args=[]"
    "ACSPL FCLEAR axes=SYSTEM args=[]"
    "ACSPL FCLEAR axes=ALL args=[]"
    "ACSPL SS1RESET axes=[2] args=[]"
    "ACSPL SS1RESET/f axes=[0] args=[]"
    "ACSPL SET axes=[2] args=[1,12.5]"
    "ACSPL CONNECT axes=[2] formula=[aPoS1  +  (1/0)]"
    "ACSPL DEPENDS axes=[2,0,2] args=[]"
    "ACSPL MASTER axes=[0] formula=[5*rVel(1) + mark (2)]"
    "ACSPL SLAVE/p/t axes=[0] args=[-500,500]"
    "ACSPL PTP/r/v axes=[2] args=[7,20]"
    "PTP axis=2 target=7 relative velocity=20"
    "ACSPL PTP/w axes=[0,2] args=[10,15]"
    "ACSPL GO axes=ALL args=[]"
    "ACSPL JOG/v axes=[0,2] args=[6,-1,1]"
    "ACSPL MPOINT axes=[0,2] array=SAMPLES shape=[2,4] used=[2,3] first=11 last=22"
    "ACSPL MPOINT axes=[0,2] array=SAMPLES shape=[2,4] used=[2,2] first=11 last=21"
    "ACSPL MPOINT axes=[0] array=RAIL shape=[1,4] used=[1,2] first=15 last=25"
    "ACSPL PROJECTION axes=[0,2,3] array=PLANEMAP shape=[3,2] first=1 last=2.5"
    "ACSPL XSEG/a/b/d/f/g/j/q/s/v axes=[0,2] args=[0,0,100,30,20,0.5,15,0.25,50,1,1,0.25,0,1,1,50]"
    "ACSPL LINE/t axes=[0,2] args=[4,5,6]"
    "ACSPL LINE/a/m axes=[0] args=[1,2,100,20]"
    "ACSPL ARC1/s axes=[0] args=[1,2,3,4,-1,5]"
    "ACSPL ARC2/d axes=[0] args=[1,2,-3,4]"
    "ACSPL SPATH/g axes=[0,2] args=[0,0]"
    "ACSPL HALT/e axes=[0,2] args=[]"
    "ACSPL DISABLE axes=ALL args=[]"
    "ACSPL MARK axes=[1] args=[]"
    "POSITION=0")
    string(FIND "${trace}" "${expected}" matched)
    if(matched EQUAL -1)
        message(FATAL_ERROR "Missing '${expected}' in:\n${trace}")
    endif()
endforeach()

if(trace MATCHES "ACSPL (APOS|RVEL) axes=" OR trace MATCHES "ACSPL MARK axes=\\[2\\]")
    message(FATAL_ERROR "A motion formula was evaluated by RT:\n${trace}")
endif()

set(invalid "${CMAKE_CURRENT_BINARY_DIR}/invalid-vendor-axis.prg")
foreach(source IN ITEMS "MPOINT (0,1), data(1,2)" "MPOINT (0,1), data, 4"
    "MPOINT 0, requested, 1" "PROJECTION (0,1,2), data")
    file(WRITE "${invalid}" "REAL data(3)(3)\nINT requested = 4\n${source}\nSTOP\n")
    execute_process(COMMAND "${CLI}" check "${invalid}"
        OUTPUT_VARIABLE trace ERROR_VARIABLE error RESULT_VARIABLE result TIMEOUT 10)
    if(NOT result EQUAL 1 OR NOT error MATCHES "line 3:")
        message(FATAL_ERROR "Accepted invalid motion array '${source}'\n${trace}\n${error}")
    endif()
endforeach()

file(WRITE "${invalid}" "REAL data(3)(3)\nINT requested = 4\nMPOINT (0,1), data, requested\nSTOP\n")
execute_process(COMMAND "${CLI}" run "${invalid}"
    OUTPUT_VARIABLE range_trace ERROR_VARIABLE range_error RESULT_VARIABLE range_result TIMEOUT 10)
if(NOT range_result EQUAL 1 OR NOT range_trace MATCHES "FAULT" OR range_trace MATCHES "ACSPL MPOINT axes=")
    message(FATAL_ERROR "MPOINT did not reject an out-of-range runtime count:\n${range_trace}\n${range_error}")
endif()

foreach(source IN ITEMS "PTP/v 0, 10" "PTP/a 0, 10" "ENABLE 64" "JOG (0,1), +" "ENABLE ALL, 1"
    "SS1RESET/f (0,1)" "SS1RESET 0, 1" "XSEG/v (0,1), 0,0" "LINE/t/v (0,1), 0,0,1,1"
    "LINE/o (0,1), 0,0,1,1" "CONNECT RPOS64=0" "MASTER RPOS(0)=0" "CONNECT RPOS(0)=(1+)")
    file(WRITE "${invalid}" "${source}\nSTOP\n")
    execute_process(COMMAND "${CLI}" check "${invalid}"
        OUTPUT_VARIABLE trace ERROR_VARIABLE error RESULT_VARIABLE result TIMEOUT 10)
    if(NOT result EQUAL 1 OR NOT error MATCHES "line 1:")
        message(FATAL_ERROR "Accepted invalid instruction '${source}'\n${trace}\n${error}")
    endif()
endforeach()
