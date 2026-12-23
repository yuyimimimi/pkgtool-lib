# Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
# Builds the header-only JSON interpreter smoke test.
add_library(pkgtool_json INTERFACE)
target_include_directories(pkgtool_json INTERFACE include)

add_executable(pkgtool_json_smoke tests/pkgtool_json_smoke.c)
target_link_libraries(pkgtool_json_smoke PRIVATE pkgtool_json)
target_compile_options(pkgtool_json_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

add_test(
    NAME pkgtool_json_smoke
    COMMAND pkgtool_json_smoke
)
