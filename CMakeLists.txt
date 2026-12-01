cmake_minimum_required(VERSION 3.16)

project(nimbus VERSION 0.1.0 LANGUAGES C)

option(NIMBUS_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(NIMBUS_BUILD_TESTS "Build the C tests" ON)
option(NIMBUS_BUILD_EXAMPLES "Build the C examples" ON)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# Put the shared library at the top of the build tree (build/libnimbus.so), which is where the
# Julia package looks for it by default.
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

set(NIMBUS_WARNINGS -Wall -Wextra -Wpedantic -Werror)

if(NIMBUS_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer
                        -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------------------------
# Library
# ---------------------------------------------------------------------------------------------
add_library(nimbus SHARED
    src/core.c
    src/stats.c
    src/spline.c
)
target_include_directories(nimbus PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(nimbus PRIVATE ${NIMBUS_WARNINGS})
target_compile_definitions(nimbus PRIVATE NB_BUILDING_LIBRARY)
set_target_properties(nimbus PROPERTIES
    C_VISIBILITY_PRESET hidden
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
)
find_library(MATH_LIBRARY m)
if(MATH_LIBRARY)
    target_link_libraries(nimbus PRIVATE ${MATH_LIBRARY})
endif()

# ---------------------------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------------------------
if(NIMBUS_BUILD_TESTS)
    enable_testing()
    foreach(name stats spline)
        add_executable(test_${name} tests/c/test_${name}.c)
        target_compile_options(test_${name} PRIVATE ${NIMBUS_WARNINGS})
        target_link_libraries(test_${name} PRIVATE nimbus ${MATH_LIBRARY})
        add_test(NAME ${name} COMMAND test_${name})
    endforeach()
endif()

# ---------------------------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------------------------
if(NIMBUS_BUILD_EXAMPLES)
    add_executable(spline_demo examples/c/spline_demo.c)
    target_compile_options(spline_demo PRIVATE ${NIMBUS_WARNINGS})
    target_link_libraries(spline_demo PRIVATE nimbus ${MATH_LIBRARY})
endif()

# ---------------------------------------------------------------------------------------------
# Formatting
# ---------------------------------------------------------------------------------------------
find_program(CLANG_FORMAT_EXE NAMES clang-format)
file(GLOB_RECURSE NIMBUS_FORMAT_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/c/*.c
    ${CMAKE_CURRENT_SOURCE_DIR}/examples/c/*.c
)
if(CLANG_FORMAT_EXE)
    add_custom_target(format-check
        COMMAND ${CLANG_FORMAT_EXE} --dry-run --Werror ${NIMBUS_FORMAT_SOURCES}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Checking C formatting with clang-format"
        VERBATIM
    )
    add_custom_target(format
        COMMAND ${CLANG_FORMAT_EXE} -i ${NIMBUS_FORMAT_SOURCES}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "Formatting C sources with clang-format"
        VERBATIM
    )
else()
    add_custom_target(format-check
        COMMAND ${CMAKE_COMMAND} -E echo "clang-format not found" && ${CMAKE_COMMAND} -E false
    )
endif()
