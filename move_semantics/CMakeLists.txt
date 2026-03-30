cmake_minimum_required(VERSION 3.14)
project(move_semantics_tutorial CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Common warning flags
set(WARN_FLAGS -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor)

function(add_tutorial name src)
    add_executable(${name} ${src})
    target_compile_options(${name} PRIVATE ${WARN_FLAGS})
endfunction()

add_tutorial(01_rvalue_refs          01_rvalue_references.cpp)
add_tutorial(02_rule_of_five         02_move_constructor_rule_of_five.cpp)
add_tutorial(03_move_forward         03_std_move_and_forwarding.cpp)
add_tutorial(04_stl_containers       04_move_semantics_stl_containers.cpp)
add_tutorial(05_unique_ptr           05_unique_ptr_and_ownership.cpp)
add_tutorial(06_move_only_patterns   06_move_only_types_and_patterns.cpp)

# Build all: cmake -B build && cmake --build build
# Run one:   ./build/01_rvalue_refs
