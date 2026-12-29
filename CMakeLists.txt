cmake_minimum_required(VERSION 3.20)

project(trishula_telemetry_ringbuffer
    VERSION 1.0.0
    DESCRIPTION "Lock-free SPSC ring buffer and deterministic clock-floor telemetry logger"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(ENABLE_TSAN "Enable ThreadSanitizer" OFF)

find_package(Threads REQUIRED)

add_library(trishula_telemetry
    src/clock_floor_logger.cpp
    src/sha256.cpp
    src/segment_writer.cpp
)
target_include_directories(trishula_telemetry
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(trishula_telemetry PUBLIC Threads::Threads)

if(MSVC)
    target_compile_options(trishula_telemetry PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(trishula_telemetry PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    if(ENABLE_ASAN)
        target_compile_options(trishula_telemetry PUBLIC -fsanitize=address -fno-omit-frame-pointer)
        target_link_options(trishula_telemetry PUBLIC -fsanitize=address)
    endif()
    if(ENABLE_UBSAN)
        target_compile_options(trishula_telemetry PUBLIC -fsanitize=undefined)
        target_link_options(trishula_telemetry PUBLIC -fsanitize=undefined)
    endif()
    if(ENABLE_TSAN)
        target_compile_options(trishula_telemetry PUBLIC -fsanitize=thread)
        target_link_options(trishula_telemetry PUBLIC -fsanitize=thread)
    endif()
endif()

add_executable(trishula_telemetry_demo src/main.cpp)
target_link_libraries(trishula_telemetry_demo PRIVATE trishula_telemetry)

add_executable(trishula_telemetry_bench src/bench.cpp)
target_link_libraries(trishula_telemetry_bench PRIVATE trishula_telemetry)

enable_testing()
add_executable(trishula_telemetry_tests tests/test_ring_buffer.cpp)
target_link_libraries(trishula_telemetry_tests PRIVATE trishula_telemetry)
add_test(NAME trishula_telemetry_tests COMMAND trishula_telemetry_tests)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS trishula_telemetry
    EXPORT trishula_telemetryTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT trishula_telemetryTargets
    FILE trishula_telemetryTargets.cmake
    NAMESPACE trishula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/trishula_telemetry
)
configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/trishula_telemetryConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/trishula_telemetryConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/trishula_telemetry
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/trishula_telemetryConfig.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/trishula_telemetry
)
