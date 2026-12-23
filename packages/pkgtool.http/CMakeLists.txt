# Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source.
# Builds the header-only HTTP object library and its tests.
find_package(Threads REQUIRED)
find_package(OpenSSL 3.0 REQUIRED COMPONENTS SSL Crypto)

add_library(pkgtool_http INTERFACE)

target_include_directories(pkgtool_http
    INTERFACE
        include
        internal
        internal/message/include
        internal/message/internal
        internal/server
        internal/server/internal
        internal/server/config
        internal/storage
        internal/storage/config
)

target_compile_definitions(pkgtool_http INTERFACE
    _POSIX_C_SOURCE=200809L
)

target_compile_options(pkgtool_http INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)

target_link_libraries(pkgtool_http
    INTERFACE
        pkgtool_network
        pkgtool_json
        Threads::Threads
        OpenSSL::SSL
        OpenSSL::Crypto
)

add_executable(pkgtool_http_message_smoke
    tests/pkgtool_http_message_smoke.c
)
target_include_directories(pkgtool_http_message_smoke PRIVATE
    internal/message/include
)
target_compile_options(pkgtool_http_message_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_message_smoke PRIVATE pkgtool_http)
add_test(
    NAME pkgtool_http_message_smoke
    COMMAND pkgtool_http_message_smoke
)

add_executable(pkgtool_http_advanced_routing_smoke
    tests/http_advanced_routing_smoke.c
)
target_compile_definitions(pkgtool_http_advanced_routing_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http_advanced_routing_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_advanced_routing_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http_advanced_routing_smoke
    COMMAND pkgtool_http_advanced_routing_smoke
)

add_executable(pkgtool_http_multipart_server_smoke
    tests/http_multipart_server_smoke.c
)
target_compile_definitions(pkgtool_http_multipart_server_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http_multipart_server_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_multipart_server_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http_multipart_server_smoke
    COMMAND pkgtool_http_multipart_server_smoke
)

add_executable(pkgtool_http2_frame_parser_smoke
    tests/http2_frame_parser_smoke.c
)
target_compile_options(pkgtool_http2_frame_parser_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_frame_parser_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_frame_parser_smoke
    COMMAND pkgtool_http2_frame_parser_smoke
)

add_executable(pkgtool_http2_settings_smoke
    tests/http2_settings_smoke.c
)
target_compile_options(pkgtool_http2_settings_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_settings_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_settings_smoke
    COMMAND pkgtool_http2_settings_smoke
)

add_executable(pkgtool_http2_stream_smoke
    tests/http2_stream_smoke.c
)
target_compile_options(pkgtool_http2_stream_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_stream_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_stream_smoke
    COMMAND pkgtool_http2_stream_smoke
)

add_executable(pkgtool_http2_connection_smoke
    tests/http2_connection_smoke.c
)
target_compile_options(pkgtool_http2_connection_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_connection_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_connection_smoke
    COMMAND pkgtool_http2_connection_smoke
)

add_executable(pkgtool_http2_connection_error_smoke
    tests/http2_connection_error_smoke.c
)
target_compile_options(pkgtool_http2_connection_error_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_connection_error_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_connection_error_smoke
    COMMAND pkgtool_http2_connection_error_smoke
)

add_executable(pkgtool_http2_hpack_smoke
    tests/http2_hpack_smoke.c
)
target_compile_options(pkgtool_http2_hpack_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_hpack_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_hpack_smoke
    COMMAND pkgtool_http2_hpack_smoke
)

add_executable(pkgtool_http2_structured_request_smoke
    tests/http2_structured_request_smoke.c
)
target_compile_options(pkgtool_http2_structured_request_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_structured_request_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http2_structured_request_smoke
    COMMAND pkgtool_http2_structured_request_smoke
)

add_executable(pkgtool_http_protocol_registry_smoke
    tests/http_protocol_registry_smoke.c
)
target_compile_options(pkgtool_http_protocol_registry_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_protocol_registry_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http_protocol_registry_smoke
    COMMAND pkgtool_http_protocol_registry_smoke
)

add_executable(pkgtool_http_server_smoke
    tests/http_server_smoke.c
)
target_include_directories(pkgtool_http_server_smoke PRIVATE
    internal/server
    internal/server/include
    internal/server/internal
    internal/server/config
)
target_compile_definitions(pkgtool_http_server_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http_server_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_server_smoke
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)
add_test(
    NAME pkgtool_http_server_smoke
    COMMAND pkgtool_http_server_smoke
)

add_executable(pkgtool_https_server_smoke
    tests/https_server_smoke.c
)
target_include_directories(pkgtool_https_server_smoke PRIVATE
    internal/server
    internal/server/include
    internal/server/internal
    internal/server/config
)
target_compile_definitions(pkgtool_https_server_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_https_server_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_https_server_smoke
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)
add_test(
    NAME pkgtool_https_server_smoke
    COMMAND pkgtool_https_server_smoke
)

add_executable(pkgtool_https_h2_smoke
    tests/https_h2_smoke.c
)
target_compile_definitions(pkgtool_https_h2_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_https_h2_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_https_h2_smoke
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)
add_test(
    NAME pkgtool_https_h2_smoke
    COMMAND pkgtool_https_h2_smoke
)

add_executable(pkgtool_http2_cleartext_smoke
    tests/http2_cleartext_smoke.c
)
target_compile_definitions(pkgtool_http2_cleartext_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http2_cleartext_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_cleartext_smoke
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)
add_test(
    NAME pkgtool_http2_cleartext_smoke
    COMMAND pkgtool_http2_cleartext_smoke
)

add_executable(pkgtool_http2_interop_server
    tests/http2_interop_server.c
)
target_compile_definitions(pkgtool_http2_interop_server PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http2_interop_server PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http2_interop_server
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)

add_executable(pkgtool_http_application_smoke
    tests/http_application_smoke.c
)
target_compile_definitions(pkgtool_http_application_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http_application_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_application_smoke
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)
add_test(
    NAME pkgtool_http_application_smoke
    COMMAND pkgtool_http_application_smoke
)

add_executable(pkgtool_http_async_handler_smoke
    tests/http_async_handler_smoke.c
)
target_compile_definitions(pkgtool_http_async_handler_smoke PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http_async_handler_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_async_handler_smoke
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)
add_test(
    NAME pkgtool_http_async_handler_smoke
    COMMAND pkgtool_http_async_handler_smoke
)

add_executable(pkgtool_http_benchmark
    tests/http_benchmark.c
)
target_compile_definitions(pkgtool_http_benchmark PRIVATE
    _POSIX_C_SOURCE=200809L
)
target_compile_options(pkgtool_http_benchmark PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_benchmark
    PRIVATE pkgtool_http Threads::Threads OpenSSL::SSL OpenSSL::Crypto
)

add_executable(pkgtool_http_slab_smoke
    tests/http_slab_smoke.c
)
target_include_directories(pkgtool_http_slab_smoke PRIVATE
    internal/storage
    internal/storage/config
)
target_compile_options(pkgtool_http_slab_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_slab_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http_slab_smoke
    COMMAND pkgtool_http_slab_smoke
)

add_executable(pkgtool_http_file_header_order_smoke
    tests/http_file_header_order_smoke.c
)
target_compile_options(pkgtool_http_file_header_order_smoke PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
)
target_link_libraries(pkgtool_http_file_header_order_smoke
    PRIVATE pkgtool_http Threads::Threads
)
add_test(
    NAME pkgtool_http_file_header_order_smoke
    COMMAND pkgtool_http_file_header_order_smoke
)

find_program(PKGTOOL_HTTP_NODE node)
if(PKGTOOL_HTTP_NODE)
    add_test(
        NAME pkgtool_http_support_contracts
        COMMAND
            "${PKGTOOL_HTTP_NODE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_support_contracts.mjs"
    )
endif()
