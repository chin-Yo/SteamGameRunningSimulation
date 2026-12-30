# Drive only search, filters and the log. Never start a real Steam session.
set(ENV{GPUI_KIT_DRIVER} stdin)
execute_process(
    COMMAND "${APP}"
    INPUT_FILE "${CMAKE_CURRENT_LIST_DIR}/window.txt"
    OUTPUT_VARIABLE reply RESULT_VARIABLE result
    ENCODING UTF-8 TIMEOUT 20)
if(NOT result EQUAL 0 OR reply MATCHES [["ok":false]] OR
   NOT reply MATCHES [["value":"123测试"]] OR
   NOT reply MATCHES [["selected":true]] OR
   NOT reply MATCHES [["disabled":true]])
    message(FATAL_ERROR "Window test failed (${result})\n${reply}")
endif()
