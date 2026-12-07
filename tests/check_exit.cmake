execute_process(
    COMMAND "${SIMULATOR}" "${IMAGE}" "--cache=${CACHE_MODE}"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    TIMEOUT 5
)

if(NOT "${status}" STREQUAL "${EXPECTED}")
    message(FATAL_ERROR "Expected process status ${EXPECTED}, got ${status}\n${output}${error}")
endif()

if(DEFINED DIAGNOSTIC)
    string(FIND "${error}" "${DIAGNOSTIC}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Expected diagnostic '${DIAGNOSTIC}', got '${error}'")
    endif()
elseif(NOT output STREQUAL "" OR NOT error STREQUAL "")
    message(FATAL_ERROR "Unexpected output\n${output}${error}")
endif()
