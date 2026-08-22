cmake_minimum_required(VERSION 3.20)

project(uvm_package_smoke LANGUAGES CXX)

include(CTest)
find_package(uvm 0.1 CONFIG REQUIRED)

add_executable(uvm_package_smoke main.cpp)
target_link_libraries(uvm_package_smoke PRIVATE uvm::core)

add_test(NAME package-smoke COMMAND uvm_package_smoke)
