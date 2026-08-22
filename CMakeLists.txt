cmake_minimum_required(VERSION 3.20)

project(
    uvm
    VERSION 0.1.0
    DESCRIPTION "A compact, validated register virtual machine"
    LANGUAGES CXX
)

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    include(CTest)
endif()

set(CMAKE_CXX_EXTENSIONS OFF)

option(UVM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(UVM_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(UVM_BUILD_FUZZERS "Build libFuzzer targets with Clang" OFF)

function(uvm_apply_project_options target)
    target_compile_features(${target} PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        if(UVM_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(UVM_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()

    if(UVM_ENABLE_SANITIZERS)
        if(MSVC)
            message(FATAL_ERROR "UVM_ENABLE_SANITIZERS requires GCC or Clang")
        endif()
        target_compile_options(
            ${target} PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
            -fno-sanitize-recover=all
        )
        target_link_options(
            ${target} PRIVATE
            -fsanitize=address,undefined -fno-omit-frame-pointer
        )
    endif()
endfunction()

add_library(
    uvm_core
    STATIC
    src/assembler.cpp
    src/disassembler.cpp
    src/format.cpp
    src/vm.cpp
)
add_library(uvm::core ALIAS uvm_core)
set_target_properties(uvm_core PROPERTIES EXPORT_NAME core)
target_compile_features(uvm_core PUBLIC cxx_std_20)
uvm_apply_project_options(uvm_core)
target_include_directories(
    uvm_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

add_executable(uvm apps/uvm_main.cpp)
target_link_libraries(uvm PRIVATE uvm_core)
uvm_apply_project_options(uvm)

add_executable(uasm apps/uasm_main.cpp)
target_link_libraries(uasm PRIVATE uvm_core)
uvm_apply_project_options(uasm)

add_executable(udis apps/udis_main.cpp)
target_link_libraries(udis PRIVATE uvm_core)
uvm_apply_project_options(udis)

if(BUILD_TESTING AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_executable(uvm_tests tests/tests.cpp)
    target_link_libraries(uvm_tests PRIVATE uvm_core)
    uvm_apply_project_options(uvm_tests)
    add_test(NAME unit COMMAND uvm_tests)

    add_test(
        NAME cli
        COMMAND
            ${CMAKE_COMMAND}
            -DUASM=$<TARGET_FILE:uasm>
            -DUVM=$<TARGET_FILE:uvm>
            -DUDIS=$<TARGET_FILE:udis>
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/fib20.uasm
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/cli-test/fib20.uvm
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_test.cmake
    )
    set_tests_properties(unit cli PROPERTIES TIMEOUT 30)
endif()

if(UVM_BUILD_FUZZERS)
    if(WIN32 OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "UVM_BUILD_FUZZERS requires Clang on a non-Windows host")
    endif()
    add_executable(uvm_decode_fuzz tests/fuzz_decode.cpp src/format.cpp)
    target_include_directories(uvm_decode_fuzz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    uvm_apply_project_options(uvm_decode_fuzz)
    target_compile_options(
        uvm_decode_fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
    )
    target_link_options(
        uvm_decode_fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-omit-frame-pointer
    )

    add_executable(uvm_runtime_fuzz tests/fuzz_vm.cpp src/format.cpp src/vm.cpp)
    target_include_directories(uvm_runtime_fuzz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    uvm_apply_project_options(uvm_runtime_fuzz)
    target_compile_options(
        uvm_runtime_fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
    )
    target_link_options(
        uvm_runtime_fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-omit-frame-pointer
    )
endif()

install(TARGETS uvm uasm udis RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(
    TARGETS uvm_core
    EXPORT uvmTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

set(UVM_CMAKE_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/uvm")
configure_package_config_file(
    cmake/uvmConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/uvmConfig.cmake
    INSTALL_DESTINATION ${UVM_CMAKE_INSTALL_DIR}
    NO_SET_AND_CHECK_MACRO
    NO_CHECK_REQUIRED_COMPONENTS_MACRO
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/uvmConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion
)
install(
    EXPORT uvmTargets
    FILE uvmTargets.cmake
    NAMESPACE uvm::
    DESTINATION ${UVM_CMAKE_INSTALL_DIR}
)
install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/uvmConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/uvmConfigVersion.cmake
    DESTINATION ${UVM_CMAKE_INSTALL_DIR}
)
