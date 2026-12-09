cmake_minimum_required(VERSION 3.20)

project(itantra_edge_core
    VERSION 0.1.0
    DESCRIPTION "Project iTantra C++20 framing, CRC-16, and FEC core"
    LANGUAGES CXX C
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

option(ITANTRA_BUILD_SHARED "Build itantra_edge_core as a shared library instead of static" OFF)
option(ITANTRA_BUILD_TESTS "Build edge-cpp-core unit and integration tests" ON)

include(GenerateExportHeader)

set(LIB_TYPE STATIC)
if(ITANTRA_BUILD_SHARED)
    set(LIB_TYPE SHARED)
endif()

add_library(itantra_edge_core ${LIB_TYPE}
    src/crc_integrity.cpp
    src/fec_codec.cpp
    src/itantra_c_api.cpp
)

target_include_directories(itantra_edge_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
        $<INSTALL_INTERFACE:include>
)

target_compile_definitions(itantra_edge_core
    PRIVATE
        ITANTRA_EDGE_EXPORTS
        $<$<BOOL:${ITANTRA_BUILD_SHARED}>:ITANTRA_EDGE_BUILD_SHARED>
)

if(MSVC)
    target_compile_options(itantra_edge_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(itantra_edge_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

generate_export_header(itantra_edge_core
    BASE_NAME ITANTRA_EDGE
    EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/itantra_edge_export.h"
)

if(ITANTRA_BUILD_TESTS)
    enable_testing()

    set(TEST_TARGETS
        test_payload
        test_crc
        test_fec
        test_crc_fec_e2e
        test_c_api
    )

    foreach(test_name IN LISTS TEST_TARGETS)
        add_executable(${test_name} "tests/${test_name}.cpp")
        target_link_libraries(${test_name} PRIVATE itantra_edge_core)
        if(MSVC)
            target_compile_options(${test_name} PRIVATE /W4 /permissive-)
        else()
            target_compile_options(${test_name} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach()
endif()