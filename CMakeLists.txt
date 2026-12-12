cmake_minimum_required(VERSION 3.20)

project(admin_invisibility LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(invis_enable_strict_warnings target)
    if (MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /WX
            /external:anglebrackets
            /external:W0
        )
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Werror
        )
    endif()
endfunction()

option(INVIS_BUILD_TESTS "Build policy tests and, with the component, network tests" ON)
option(INVIS_BUILD_COMPONENT "Build the open.mp component" ON)
set(OPENMP_SOURCE_DIR "" CACHE PATH "Path to the open.mp source checkout")

if (INVIS_BUILD_COMPONENT)
    if (NOT IS_DIRECTORY "${OPENMP_SOURCE_DIR}")
        message(FATAL_ERROR
            "INVIS_BUILD_COMPONENT=ON requires OPENMP_SOURCE_DIR to name an existing "
            "open.mp source directory.")
    endif()

    set(INVIS_REQUIRED_OPENMP_FILES
        "${OPENMP_SOURCE_DIR}/SDK/CMakeLists.txt"
        "${OPENMP_SOURCE_DIR}/SDK/lib/glm/CMakeLists.txt"
        "${OPENMP_SOURCE_DIR}/SDK/lib/robin-hood-hashing/CMakeLists.txt"
        "${OPENMP_SOURCE_DIR}/SDK/lib/span-lite/CMakeLists.txt"
        "${OPENMP_SOURCE_DIR}/SDK/lib/string-view-lite/CMakeLists.txt"
        "${OPENMP_SOURCE_DIR}/Shared/Network/CMakeLists.txt"
        "${OPENMP_SOURCE_DIR}/Shared/NetCode/textlabel.hpp"
        "${OPENMP_SOURCE_DIR}/lib/pawn/source/amx/amx.h"
    )
    foreach (INVIS_REQUIRED_OPENMP_FILE IN LISTS INVIS_REQUIRED_OPENMP_FILES)
        if (NOT EXISTS "${INVIS_REQUIRED_OPENMP_FILE}")
            message(FATAL_ERROR
                "Missing required open.mp submodule file: ${INVIS_REQUIRED_OPENMP_FILE}\n"
                "Run: git -C ${OPENMP_SOURCE_DIR} submodule update --init --recursive")
        endif()
    endforeach()

endif()

if (INVIS_BUILD_TESTS)
    enable_testing()

    add_executable(visibility_policy_tests
        src/visibility_policy.cpp
        tests/visibility_policy_test.cpp
    )
    set_target_properties(visibility_policy_tests PROPERTIES
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    target_include_directories(visibility_policy_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    invis_enable_strict_warnings(visibility_policy_tests)

    add_test(NAME visibility_policy_tests COMMAND visibility_policy_tests)
endif()

if (INVIS_BUILD_COMPONENT)
    add_subdirectory(
        "${OPENMP_SOURCE_DIR}/SDK"
        "${CMAKE_BINARY_DIR}/openmp-sdk"
    )
    add_subdirectory(
        "${OPENMP_SOURCE_DIR}/Shared/Network"
        "${CMAKE_BINARY_DIR}/openmp-network"
    )

    # Keep strict warnings for this project, treating SDK headers as external.
    target_include_directories(OMP-Network SYSTEM PRIVATE
        "$<TARGET_PROPERTY:OMP-SDK,INTERFACE_INCLUDE_DIRECTORIES>"
    )

    function(invis_link_openmp target)
        target_link_libraries(${target} PRIVATE OMP-SDK OMP-Network)
        target_include_directories(${target} SYSTEM PRIVATE
            "${OPENMP_SOURCE_DIR}/Shared"
            "$<TARGET_PROPERTY:OMP-Network,INTERFACE_INCLUDE_DIRECTORIES>"
        )
    endfunction()

    set(INVIS_NETWORK_SOURCES
        src/label_visibility.cpp
        src/marker_packet_filter.cpp
        src/visibility_policy.cpp
    )

    if (INVIS_BUILD_TESTS)
        add_executable(visibility_network_tests
            tests/visibility_network_test.cpp
            ${INVIS_NETWORK_SOURCES}
        )
        target_include_directories(visibility_network_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src"
        )
        invis_link_openmp(visibility_network_tests)
        invis_enable_strict_warnings(visibility_network_tests)
        add_test(NAME visibility_network_tests COMMAND visibility_network_tests)
    endif()

    add_library(admin_invisibility SHARED
        ${INVIS_NETWORK_SOURCES}
        src/admin_invisibility_component.cpp
    )
    target_include_directories(admin_invisibility PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_include_directories(admin_invisibility SYSTEM PRIVATE
        "${OPENMP_SOURCE_DIR}/lib/pawn/source"
        "$<$<PLATFORM_ID:Linux>:${OPENMP_SOURCE_DIR}/lib/pawn/source/linux>"
    )
    target_compile_definitions(admin_invisibility PRIVATE
        PAWN_CELL_SIZE=32
        HAVE_STDINT_H=1
    )
    invis_link_openmp(admin_invisibility)
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Match open.mp and keep the component's C++ runtime symbols private.
        target_compile_options(admin_invisibility PRIVATE -fvisibility=hidden -fno-sized-deallocation)
        target_link_options(admin_invisibility PRIVATE -static-libstdc++ -Wl,--exclude-libs,ALL)
    endif()
    invis_enable_strict_warnings(admin_invisibility)
    set_target_properties(admin_invisibility PROPERTIES
        PREFIX ""
        OUTPUT_NAME "admin_invisibility"
    )
endif()
