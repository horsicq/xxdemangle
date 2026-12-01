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

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND EXISTS "/dev/full")
    execute_process(COMMAND "${CLI}" _Z3foov OUTPUT_FILE /dev/full RESULT_VARIABLE status)
    if(NOT status STREQUAL "1")
        message(FATAL_ERROR "CLI should report buffered output failures through its exit status")
    endif()
endif()
