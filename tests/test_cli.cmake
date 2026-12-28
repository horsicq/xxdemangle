string(REPEAT "x" 65536 longest)
set(input "${CMAKE_CURRENT_BINARY_DIR}/xxdemangle_cli_input.txt")
file(WRITE "${input}" "\n${longest}\r\n${longest}x\n${longest}xxx\r\n_Z3foov")
execute_process(COMMAND "${CLI}" INPUT_FILE "${input}"
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
set(too_long "xxdemangle: input line exceeds 65536 bytes\n")
if(NOT status STREQUAL "1" OR NOT output STREQUAL "\n${longest}\nfoo()\n" OR
   NOT error STREQUAL "${too_long}${too_long}")
    message(FATAL_ERROR "CLI failed to handle blank, maximum-length, or overlong input lines")
endif()

execute_process(COMMAND "${CLI}" --help
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
if(NOT status STREQUAL "0" OR NOT output MATCHES "Usage:" OR NOT error STREQUAL "")
    message(FATAL_ERROR "CLI help should succeed and print usage to stdout")
endif()

execute_process(COMMAND "${CLI}" _ZL1fi _ZN1NL1fEi _ZGVZN1NL1fEiE1x _ZL _ZLL1fi _ZLSt1fi
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR NOT output STREQUAL
   "f(int)\nN::f(int)\nguard variable for N::f(int)::x\n_ZL\n_ZLL1fi\n_ZLSt1fi\n")
    message(FATAL_ERROR "CLI should demangle internal-linkage names and preserve malformed names")
endif()

execute_process(COMMAND "${CLI}" _ZN3VecIiEC5Ev _ZN3VecIiED5Ev _ZN3FooC6Ev _ZN3FooD6Ev
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
if(NOT status STREQUAL "0" OR NOT error STREQUAL "" OR NOT output STREQUAL
   "Vec<int>::Vec()\nVec<int>::~Vec()\n_ZN3FooC6Ev\n_ZN3FooD6Ev\n")
    message(FATAL_ERROR "CLI should demangle C5/D5 aliases and preserve unknown variants")
endif()

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND EXISTS "/dev/full")
    execute_process(COMMAND "${CLI}" _Z3foov OUTPUT_FILE /dev/full RESULT_VARIABLE status)
    if(NOT status STREQUAL "1")
        message(FATAL_ERROR "CLI should report buffered output failures through its exit status")
    endif()
endif()
