# Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
# Builds the unique named HTTP-server lifecycle manager.
add_library(pkgtool_http_manager STATIC
    src/http_server_manager.c
)

target_include_directories(pkgtool_http_manager
    PUBLIC include
    PRIVATE . internal
)

target_compile_options(pkgtool_http_manager PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

target_link_libraries(pkgtool_http_manager
    PUBLIC pkgtool_http
)

add_executable(pkgtool_http_manager_smoke
    tests/http_server_manager_smoke.c
)

target_compile_definitions(pkgtool_http_manager_smoke
    PRIVATE _POSIX_C_SOURCE=200809L
)

target_compile_options(pkgtool_http_manager_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

target_link_libraries(pkgtool_http_manager_smoke
    PRIVATE pkgtool_http_manager
)

add_test(
    NAME pkgtool_http_manager_smoke
    COMMAND pkgtool_http_manager_smoke
)

find_program(PKGTOOL_HTTP_MANAGER_BASH bash)
find_program(PKGTOOL_HTTP_MANAGER_NM nm)

if(PKGTOOL_HTTP_MANAGER_BASH AND PKGTOOL_HTTP_MANAGER_NM)
    add_test(
        NAME pkgtool_http_manager_symbol_surface
        COMMAND
            "${PKGTOOL_HTTP_MANAGER_BASH}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_manager_symbols.sh"
            "$<TARGET_FILE:pkgtool_http_manager>"
    )
endif()
