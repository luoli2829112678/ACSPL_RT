set(program "${CMAKE_CURRENT_BINARY_DIR}/vendor_matrix.prg")
file(WRITE "${program}" [=[
MATRIX A(2)(3) = ((1,2,3),(4,5,6)), B(3)(2) = ((2,1),(3,0),(4,2))
MATRIX C(2)(2), I(2)(2), T(3)(2), D(2)(3)
MATRIX P(2)(2) = ((0,2),(4,0)), Q(2)(2)
MATRIX H(3)(3) = ((2,0,0),(0,4,0),(0,0,8))
INT checks
MATRIXMUL(A,B,C)
checks = (C(0)(0) = 20) & (C(1)(1) = 16)
MATRIXIDENT(I)
MATRIXADD(C,I,C)
checks = checks + ((C(1)(1) = 17) & (I(1)(0) = 0))
MATRIXSUB(C,I,C)
checks = checks + (C(1)(1) = 16)
C = I + C
C = C - I
checks = checks + (C(0)(0) = 20)
MATRIXTRANS(A,T)
checks = checks + ((T(0)(1) = 4) & (T(2)(1) = 6))
MATRIXMULSC(A,2 + 1,D)
checks = checks + (D(1)(2) = 18)
D = A * (1 + 1)
checks = checks + (D(1)(2) = 12)
MATRIXMULEW(A,A,D)
checks = checks + (D(1)(2) = 36)
D = A.*D
checks = checks + (D(1)(2) = 216)
MATRIXINV(P,Q)
C = P * Q
checks = checks + ((Q(0)(1) = 0.25) & (C(0)(0) = 1) & (C(1)(1) = 1))
MATRIXINV(P,P)
MATRIXTRANS(P,P)
checks = checks + ((P(0)(1) = 0.5) & (P(1)(0) = 0.25))
MATRIXDIV(A,H,D)
checks = checks + ((D(0)(0) = 0.5) & (D(1)(2) = 0.75))
A = A / H
checks = checks + ((A(0)(0) = 0.5) & (A(1)(2) = 0.75))
STOP
]=])
execute_process(COMMAND "${CLI}" run "${program}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0 OR NOT output MATCHES "CHECKS=13")
    message(FATAL_ERROR "ACSPL matrix results differed from the expected values:\n${error}\n${output}")
endif()

set(invalid "${CMAKE_CURRENT_BINARY_DIR}/vendor_matrix_bad_shape.prg")
file(WRITE "${invalid}" "MATRIX A(2)(3)\nMATRIXIDENT(A)\nSTOP\n")
execute_process(COMMAND "${CLI}" check "${invalid}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT error MATCHES "MATRIX operation dimensions do not match")
    message(FATAL_ERROR "Expected a compile-time MATRIX shape error:\n${error}\n${output}")
endif()

set(singular "${CMAKE_CURRENT_BINARY_DIR}/vendor_matrix_singular.prg")
file(WRITE "${singular}" "MATRIX A(2)(2) = ((1,2),(2,4))\nMATRIXINV(A,A)\nSTOP\n")
execute_process(COMMAND "${CLI}" run "${singular}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result EQUAL 0 OR NOT output MATCHES "singular or non-finite MATRIX operation")
    message(FATAL_ERROR "Expected a runtime MATRIX inversion fault:\n${error}\n${output}")
endif()
