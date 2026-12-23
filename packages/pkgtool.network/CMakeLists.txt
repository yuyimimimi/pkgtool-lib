# Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
# Builds the TCP/UDP network subsystem and its socket/thread lifecycle smoke test.
find_package(Threads REQUIRED)

add_library(pkgtool_network STATIC
    src/pkgtool_network.c
)

target_include_directories(pkgtool_network
    PUBLIC include
    PRIVATE .
)

target_compile_definitions(pkgtool_network PRIVATE
    _GNU_SOURCE
    _POSIX_C_SOURCE=200809L
)

target_compile_options(pkgtool_network PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

target_link_libraries(pkgtool_network PUBLIC Threads::Threads)

add_executable(pkgtool_network_smoke
    tests/network_smoke.c
)

target_include_directories(pkgtool_network_smoke PRIVATE
    include
    .
)

target_compile_definitions(pkgtool_network_smoke PRIVATE
    _GNU_SOURCE
    _POSIX_C_SOURCE=200809L
)

target_compile_options(pkgtool_network_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

target_link_libraries(pkgtool_network_smoke
    PRIVATE pkgtool_network
)

add_test(
    NAME pkgtool_network_smoke
    COMMAND pkgtool_network_smoke
)
