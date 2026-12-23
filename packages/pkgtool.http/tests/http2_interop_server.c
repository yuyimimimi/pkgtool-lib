/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_interop_server.c
 * @brief Runs one h2c server fixture for independent HTTP/2 clients.
 * @note This executable is an interoperability fixture, not a production entry.
 */
#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "http_server.h"

static volatile sig_atomic_t interop_stop;

/**
 * @brief Handles termination signals.
 *
 * @param signal_number Signal.
 */
static void stop_handler(int signal_number) {
    (void)signal_number;
    interop_stop = 1;
}

/**
 * @brief Handles GET /interop.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void interop_get(void *context, struct http_exchange *exchange) {
    static const char body[] = "node-h2";
    (void)context;
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
}

/**
 * @brief Handles POST /interop-echo.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void interop_echo(void *context, struct http_exchange *exchange) {
    const void *body;
    size_t size = 0U;
    (void)context;
    body = http_exchange_get_body(exchange, &size);
    (void)http_exchange_set_response(
        exchange, 200, "application/octet-stream", body, size);
}

/**
 * @brief Handles GET /interop-trailers.
 *
 * @param context Unused.
 * @param exchange Exchange.
 */
static void interop_trailers(void *context, struct http_exchange *exchange) {
    static const char body[] = "trailer-body";
    static const char trailers[] =
        "x-interop-checksum: 1234\r\n"
        "x-interop-complete: yes\r\n";
    (void)context;
    (void)http_exchange_set_response(
        exchange, 200, "text/plain", body, sizeof(body) - 1U);
    (void)http_exchange_set_response_trailers(
        exchange, trailers, sizeof(trailers) - 1U);
}

/**
 * @brief Runs one h2c interoperability server.
 *
 * @param argc Argument count.
 * @param argv `port` is required; optional `bind-address` defaults to loopback.
 * @return 0 on success; 1 on failure.
 */
int main(int argc, char **argv) {
    struct http_server server;
    struct http_route *get_mapping;
    struct http_route *echo_mapping;
    struct http_route *trailer_mapping;
    char *end = NULL;
    const char *bind_address;
    unsigned long parsed_port;
    uint16_t port;
    struct timespec delay = {0, 10000000L};
    int initialized = 0;
    int exit_code = 1;
    if (argc != 2 && argc != 3)
        return 1;
    parsed_port = strtoul(argv[1], &end, 10);
    if (end == argv[1] || *end != '\0' ||
        parsed_port == 0U || parsed_port > 65535U)
        return 1;
    port = (uint16_t)parsed_port;
    bind_address = argc == 3 ? argv[2] : "127.0.0.1";
    (void)signal(SIGTERM, stop_handler);
    (void)signal(SIGINT, stop_handler);
    if (http_server_init(&server, "h2-interop") != 0)
        goto cleanup;
    initialized = 1;
    if (http_server_set_bind_address(&server, bind_address) != 0 ||
        http_server_enable_http2_cleartext(&server) != 0 ||
        http_server_set_port(&server, port) != 0 ||
        http_server_start(&server, &port) != 0) {
        goto cleanup;
    }
    get_mapping = http_server_route_request(
        &server, interop_get, "/interop", "GET", NULL);
    echo_mapping = http_server_route_request(
        &server, interop_echo, "/interop-echo", "POST", NULL);
    trailer_mapping = http_server_route_request(
        &server, interop_trailers, "/interop-trailers", "GET", NULL);
    if (get_mapping == NULL || echo_mapping == NULL ||
        trailer_mapping == NULL)
        goto cleanup;
    printf("%u\n", (unsigned int)port);
    fflush(stdout);
    while (!interop_stop)
        (void)nanosleep(&delay, NULL);
    if (http_server_stop(&server) != 0)
        goto cleanup;
    if (http_server_release(&server) != 0)
        goto cleanup;
    initialized = 0;
    exit_code = 0;

cleanup:
    if (initialized) {
        if (http_server_get_started(&server))
            (void)http_server_stop_force(&server);
        (void)http_server_release(&server);
    }
    return exit_code;
}
