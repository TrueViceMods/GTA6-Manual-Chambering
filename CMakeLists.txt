cmake_minimum_required(VERSION 3.24)
project(GTA6_Manual_Chambering LANGUAGES C CXX)

set(VISE_SDK_ROOT "B:/mod build/VISE-Offline-Luau-0.1.0-windows-x64" CACHE PATH "VISE SDK location")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT DEFINED VISE_SDK_ROOT AND DEFINED ENV{VISE_SDK_ROOT})
    set(VISE_SDK_ROOT "$ENV{VISE_SDK_ROOT}")
endif()

if(NOT VISE_SDK_ROOT)
    message(FATAL_ERROR "Set VISE_SDK_ROOT to the extracted VISE Developer SDK folder.")
endif()

# The public VISE SDK exports a CMake package under lib/cmake/VISE.
list(PREPEND CMAKE_PREFIX_PATH "${VISE_SDK_ROOT}")
find_package(VISE 0.1 CONFIG REQUIRED)

add_library(GTA6_Manual_Chambering MODULE
    src/plugin.cpp
    src/foley.cpp
    src/chamber_core.cpp
)
target_include_directories(GTA6_Manual_Chambering PRIVATE include)
target_link_libraries(GTA6_Manual_Chambering PRIVATE vise::sdk_cpp)
if(WIN32)
    target_link_libraries(GTA6_Manual_Chambering PRIVATE winmm)
endif()
target_compile_definitions(GTA6_Manual_Chambering PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
if(MSVC)
    target_compile_options(GTA6_Manual_Chambering PRIVATE /W4 /permissive-)
    set_property(TARGET GTA6_Manual_Chambering PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()
set_target_properties(GTA6_Manual_Chambering PROPERTIES
    PREFIX ""
    SUFFIX ".asi"
    OUTPUT_NAME "GTA6_Manual_Chambering"
)


option(BUILD_CHAMBER_TESTS "Build standalone chamber-state tests" ON)
if(BUILD_CHAMBER_TESTS)
    add_executable(chamber_core_tests
        tests/chamber_core_tests.cpp
        src/chamber_core.cpp
    )
    target_include_directories(chamber_core_tests PRIVATE include)
    if(MSVC)
        target_compile_options(chamber_core_tests PRIVATE /W4 /permissive-)
    endif()
    add_executable(chamber_mock_host_tests
        tests/mock_host_tests.cpp
        src/chamber_core.cpp
        src/plugin.cpp
        src/foley.cpp
    )
    target_include_directories(chamber_mock_host_tests PRIVATE include)
    target_link_libraries(chamber_mock_host_tests PRIVATE vise::sdk_cpp)
    if(WIN32)
        target_link_libraries(chamber_mock_host_tests PRIVATE winmm)
        target_compile_definitions(chamber_mock_host_tests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    endif()
    if(MSVC)
        target_compile_options(chamber_mock_host_tests PRIVATE /W4 /permissive-)
        set_property(TARGET chamber_mock_host_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    endif()
    enable_testing()
    add_test(NAME chamber_core_tests COMMAND chamber_core_tests)
    add_test(NAME chamber_mock_host_tests COMMAND chamber_mock_host_tests)
endif()
