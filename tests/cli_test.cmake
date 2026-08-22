get_filename_component(OUTPUT_DIR "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${OUTPUT_DIR}")

execute_process(
    COMMAND "${UASM}" "${SOURCE}" "${OUTPUT}"
    RESULT_VARIABLE ASSEMBLE_RESULT
    OUTPUT_VARIABLE ASSEMBLE_STDOUT
    ERROR_VARIABLE ASSEMBLE_STDERR
)
if(NOT ASSEMBLE_RESULT EQUAL 0)
    message(FATAL_ERROR "uasm failed (${ASSEMBLE_RESULT}): ${ASSEMBLE_STDERR}")
endif()
if(NOT ASSEMBLE_STDOUT MATCHES "assembled 14 instructions")
    message(FATAL_ERROR "unexpected uasm output: ${ASSEMBLE_STDOUT}")
endif()

execute_process(
    COMMAND "${UVM}" "${OUTPUT}"
    RESULT_VARIABLE RUN_RESULT
    OUTPUT_VARIABLE RUN_STDOUT
    ERROR_VARIABLE RUN_STDERR
    TIMEOUT 5
)
if(NOT RUN_RESULT EQUAL 0)
    message(FATAL_ERROR "uvm failed (${RUN_RESULT}): ${RUN_STDERR}")
endif()
if(NOT RUN_STDOUT STREQUAL "6765\n")
    message(FATAL_ERROR "unexpected VM output: ${RUN_STDOUT}")
endif()

execute_process(
    COMMAND "${UDIS}" "${OUTPUT}"
    RESULT_VARIABLE DISASSEMBLE_RESULT
    OUTPUT_VARIABLE DISASSEMBLE_STDOUT
    ERROR_VARIABLE DISASSEMBLE_STDERR
)
if(NOT DISASSEMBLE_RESULT EQUAL 0)
    message(FATAL_ERROR "udis failed (${DISASSEMBLE_RESULT}): ${DISASSEMBLE_STDERR}")
endif()
if(NOT DISASSEMBLE_STDOUT MATCHES "[.]entry L0000" OR
   NOT DISASSEMBLE_STDOUT MATCHES "halt")
    message(FATAL_ERROR "unexpected disassembly: ${DISASSEMBLE_STDOUT}")
endif()

set(BAD_BYTECODE "${OUTPUT_DIR}/bad.uvm")
file(WRITE "${BAD_BYTECODE}" "not bytecode")
execute_process(
    COMMAND "${UVM}" "${BAD_BYTECODE}"
    RESULT_VARIABLE BAD_RESULT
    OUTPUT_VARIABLE BAD_STDOUT
    ERROR_VARIABLE BAD_STDERR
    TIMEOUT 5
)
if(NOT BAD_RESULT EQUAL 4 OR NOT BAD_STDERR MATCHES "invalid bytecode")
    message(FATAL_ERROR "malformed bytecode exit contract failed: ${BAD_RESULT}; ${BAD_STDERR}")
endif()

execute_process(
    COMMAND "${UVM}" --version
    RESULT_VARIABLE VERSION_RESULT
    OUTPUT_VARIABLE VERSION_STDOUT
)
if(NOT VERSION_RESULT EQUAL 0 OR NOT VERSION_STDOUT MATCHES "uvm 0[.]1[.]0")
    message(FATAL_ERROR "version command failed: ${VERSION_STDOUT}")
endif()

execute_process(
    COMMAND "${UVM}" --help
    RESULT_VARIABLE HELP_RESULT
    OUTPUT_VARIABLE HELP_STDOUT
)
if(NOT HELP_RESULT EQUAL 0 OR NOT HELP_STDOUT MATCHES "Usage: uvm")
    message(FATAL_ERROR "help command failed: ${HELP_RESULT}; ${HELP_STDOUT}")
endif()

execute_process(
    COMMAND "${UVM}" --unknown-option
    RESULT_VARIABLE USAGE_RESULT
    ERROR_VARIABLE USAGE_STDERR
)
if(NOT USAGE_RESULT EQUAL 2 OR NOT USAGE_STDERR MATCHES "unknown option")
    message(FATAL_ERROR "usage exit contract failed: ${USAGE_RESULT}; ${USAGE_STDERR}")
endif()

set(MISSING_BYTECODE "${OUTPUT_DIR}/missing.uvm")
file(REMOVE "${MISSING_BYTECODE}")
execute_process(
    COMMAND "${UVM}" "${MISSING_BYTECODE}"
    RESULT_VARIABLE IO_RESULT
    ERROR_VARIABLE IO_STDERR
)
if(NOT IO_RESULT EQUAL 3 OR NOT IO_STDERR MATCHES "cannot open bytecode")
    message(FATAL_ERROR "I/O exit contract failed: ${IO_RESULT}; ${IO_STDERR}")
endif()

set(LOOP_SOURCE "${OUTPUT_DIR}/loop.uasm")
set(LOOP_BYTECODE "${OUTPUT_DIR}/loop.uvm")
file(WRITE "${LOOP_SOURCE}" "loop: jmp loop\n")
execute_process(
    COMMAND "${UASM}" "${LOOP_SOURCE}" "${LOOP_BYTECODE}"
    RESULT_VARIABLE LOOP_ASSEMBLE_RESULT
    ERROR_VARIABLE LOOP_ASSEMBLE_STDERR
)
if(NOT LOOP_ASSEMBLE_RESULT EQUAL 0)
    message(FATAL_ERROR "loop assembly failed: ${LOOP_ASSEMBLE_STDERR}")
endif()
execute_process(
    COMMAND "${UVM}" --max-steps 5 "${LOOP_BYTECODE}"
    RESULT_VARIABLE RUNTIME_RESULT
    ERROR_VARIABLE RUNTIME_STDERR
    TIMEOUT 5
)
if(NOT RUNTIME_RESULT EQUAL 5 OR NOT RUNTIME_STDERR MATCHES "instruction limit exceeded")
    message(FATAL_ERROR "runtime exit contract failed: ${RUNTIME_RESULT}; ${RUNTIME_STDERR}")
endif()

set(FRAMEBUFFER "${OUTPUT_DIR}/fib20.bmp")
execute_process(
    COMMAND "${UVM}" --framebuffer "${FRAMEBUFFER}" "${OUTPUT}"
    RESULT_VARIABLE FRAMEBUFFER_RESULT
    OUTPUT_VARIABLE FRAMEBUFFER_STDOUT
    ERROR_VARIABLE FRAMEBUFFER_STDERR
    TIMEOUT 5
)
if(NOT FRAMEBUFFER_RESULT EQUAL 0 OR NOT FRAMEBUFFER_STDOUT STREQUAL "6765\n")
    message(FATAL_ERROR "framebuffer command failed: ${FRAMEBUFFER_RESULT}; ${FRAMEBUFFER_STDERR}")
endif()
file(SIZE "${FRAMEBUFFER}" FRAMEBUFFER_SIZE)
if(NOT FRAMEBUFFER_SIZE EQUAL 65590)
    message(FATAL_ERROR "framebuffer output has unexpected size: ${FRAMEBUFFER_SIZE}")
endif()

execute_process(COMMAND "${UASM}" RESULT_VARIABLE UASM_USAGE_RESULT)
if(NOT UASM_USAGE_RESULT EQUAL 2)
    message(FATAL_ERROR "uasm usage exit contract failed: ${UASM_USAGE_RESULT}")
endif()

set(MISSING_SOURCE "${OUTPUT_DIR}/missing.uasm")
file(REMOVE "${MISSING_SOURCE}")
execute_process(
    COMMAND "${UASM}" "${MISSING_SOURCE}" "${OUTPUT_DIR}/missing-output.uvm"
    RESULT_VARIABLE UASM_IO_RESULT
    ERROR_VARIABLE UASM_IO_STDERR
)
if(NOT UASM_IO_RESULT EQUAL 3 OR NOT UASM_IO_STDERR MATCHES "cannot open source")
    message(FATAL_ERROR "uasm I/O exit contract failed: ${UASM_IO_RESULT}; ${UASM_IO_STDERR}")
endif()

set(BAD_SOURCE "${OUTPUT_DIR}/bad.uasm")
file(WRITE "${BAD_SOURCE}" "movi r16, 1\n")
execute_process(
    COMMAND "${UASM}" "${BAD_SOURCE}" "${OUTPUT_DIR}/bad-output.uvm"
    RESULT_VARIABLE UASM_SOURCE_RESULT
    ERROR_VARIABLE UASM_SOURCE_STDERR
)
if(NOT UASM_SOURCE_RESULT EQUAL 4 OR NOT UASM_SOURCE_STDERR MATCHES "register out of range")
    message(FATAL_ERROR
        "uasm source exit contract failed: ${UASM_SOURCE_RESULT}; ${UASM_SOURCE_STDERR}")
endif()

execute_process(COMMAND "${UDIS}" RESULT_VARIABLE UDIS_USAGE_RESULT)
if(NOT UDIS_USAGE_RESULT EQUAL 2)
    message(FATAL_ERROR "udis usage exit contract failed: ${UDIS_USAGE_RESULT}")
endif()

execute_process(
    COMMAND "${UDIS}" "${MISSING_BYTECODE}"
    RESULT_VARIABLE UDIS_IO_RESULT
    ERROR_VARIABLE UDIS_IO_STDERR
)
if(NOT UDIS_IO_RESULT EQUAL 3 OR NOT UDIS_IO_STDERR MATCHES "cannot open bytecode")
    message(FATAL_ERROR "udis I/O exit contract failed: ${UDIS_IO_RESULT}; ${UDIS_IO_STDERR}")
endif()

execute_process(
    COMMAND "${UDIS}" "${BAD_BYTECODE}"
    RESULT_VARIABLE UDIS_FORMAT_RESULT
    ERROR_VARIABLE UDIS_FORMAT_STDERR
)
if(NOT UDIS_FORMAT_RESULT EQUAL 4 OR NOT UDIS_FORMAT_STDERR MATCHES "invalid bytecode")
    message(FATAL_ERROR
        "udis format exit contract failed: ${UDIS_FORMAT_RESULT}; ${UDIS_FORMAT_STDERR}")
endif()
