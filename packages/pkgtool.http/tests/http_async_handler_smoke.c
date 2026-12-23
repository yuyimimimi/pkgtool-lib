/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_async_handler_smoke.c
 * @brief Verifies business handlers execute outside the network reactor.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "http_server.h"

struct async_response {
    int64_t code;
};

static volatile int timeout_cancel_seen;

/**
 * @brief Waits for one slow business handler.
 */
static void *slow_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct async_response *response;
    struct timespec delay = {0, 250000000L};
    (void)argc;
    (void)argv;
    (void)status;
    (void)nanosleep(&delay, NULL);
    response = (struct async_response *)calloc(1U, sizeof(*response));
    if (response == NULL || response_count == NULL) {
        free(response);
        return NULL;
    }
    response->code = 250;
    *response_count = 1;
    return response;
}

/**
 * @brief Returns one fast response.
 */
static void *fast_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct async_response *response;
    (void)argc;
    (void)argv;
    (void)status;
    response = (struct async_response *)calloc(1U, sizeof(*response));
    if (response == NULL || response_count == NULL) {
        free(response);
        return NULL;
    }
    response->code = 1;
    *response_count = 1;
    return response;
}

/**
 * @brief Observes cooperative timeout cancellation.
 */
static void *timeout_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct timespec delay = {0, 10000000L};
    int attempt;
    struct async_response *response;
    (void)argc;
    (void)argv;
    for (attempt = 0; attempt < 25; ++attempt) {
        if (pkgtool_http_status_is_cancelled(status)) {
            timeout_cancel_seen = 1;
            break;
        }
        (void)nanosleep(&delay, NULL);
    }
    response = (struct async_response *)calloc(1U, sizeof(*response));
    if (response == NULL || response_count == NULL) {
        free(response);
        return NULL;
    }
    response->code = 250;
    *response_count = 1;
    return response;
}

/**
 * @brief Releases one async response.
 */
static int async_end(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Opens one loopback socket.
 */
static int connect_loopback(uint16_t port) {
    struct sockaddr_in address;
    int socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0) {
        (void)close(socket_handle);
        return -1;
    }
    return socket_handle;
}

/**
 * @brief Sends one request and waits for one body marker.
 */
static int request_marker(
    uint16_t port, const char *request, size_t request_size,
    const char *marker, char *response, size_t capacity,
    double *elapsed_ms) {
    struct timespec start;
    struct timespec end;
    size_t received = 0U;
    int socket_handle;
    if (response == NULL || capacity == 0U)
        return 1;
    socket_handle = connect_loopback(port);
    if (socket_handle < 0)
        return 1;
    (void)clock_gettime(CLOCK_MONOTONIC, &start);
    if (send(
            socket_handle, request, request_size,
            MSG_NOSIGNAL) != (ssize_t)request_size) {
        (void)close(socket_handle);
        return 1;
    }
    while (received + 1U < capacity) {
        ssize_t size = recv(
            socket_handle, response + received,
            capacity - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (marker != NULL && strstr(response, marker) != NULL)
            break;
    }
    response[received] = '\0';
    (void)clock_gettime(CLOCK_MONOTONIC, &end);
    (void)close(socket_handle);
    if (elapsed_ms != NULL)
        *elapsed_ms =
            (double)(end.tv_sec - start.tv_sec) * 1000.0 +
            (double)(end.tv_nsec - start.tv_nsec) / 1000000.0;
    return marker == NULL || strstr(response, marker) == NULL ? 1 : 0;
}

/**
 * @brief Starts the server with slow and fast routes.
 */
static int start_server(struct http_server *server, uint16_t *port) {
    static const struct pkgtool_http_field_rule response_fields[] = {
        {"code", "int", NULL,
         offsetof(struct async_response, code), 0U, 0U},
        {0}
    };
    static const struct pkgtool_http_field_rule file_request_fields[] = {
        {"file", "http_file", "BODY", 0U, 0U,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    struct pkgtool_http_registration slow_registration;
    struct pkgtool_http_registration fast_registration;
    struct pkgtool_http_registration timeout_registration;
    struct pkgtool_http_registration limited_registration;
    struct pkgtool_http_registration file_limited_registration;
    if (pkgtool_http_registration_init(
            &slow_registration, "GET", "/async/slow", NULL,
            response_fields, sizeof(struct async_response),
            slow_handler, async_end) != 0 ||
        pkgtool_http_registration_init(
            &fast_registration, "GET", "/async/fast", NULL,
            response_fields, sizeof(struct async_response),
            fast_handler, async_end) != 0 ||
        pkgtool_http_registration_init(
            &timeout_registration, "GET", "/async/timeout", NULL,
            response_fields, sizeof(struct async_response),
            timeout_handler, async_end) != 0 ||
        pkgtool_http_registration_set_request_timeout_ms(
            &timeout_registration, 50U) != 0 ||
        pkgtool_http_registration_init(
            &limited_registration, "POST", "/async/limited", NULL,
            response_fields, sizeof(struct async_response),
            fast_handler, async_end) != 0 ||
        pkgtool_http_registration_set_request_body_limit(
            &limited_registration, 4U) != 0 ||
        pkgtool_http_registration_init(
            &file_limited_registration, "POST", "/async/file-limited",
            file_request_fields, response_fields,
            sizeof(struct async_response), fast_handler, async_end) != 0 ||
        pkgtool_http_registration_set_request_body_limit(
            &file_limited_registration, 4U) != 0 ||
        http_server_register(server, &slow_registration) != 0 ||
        http_server_register(server, &fast_registration) != 0 ||
        http_server_register(server, &timeout_registration) != 0 ||
        http_server_register(server, &limited_registration) != 0 ||
        http_server_register(server, &file_limited_registration) != 0)
        return 1;
    return http_server_start(server, port) == 0 ? 0 : 1;
}

/**
 * @brief Runs the asynchronous handler pool smoke.
 */
int main(void) {
    static const char slow_request[] =
        "GET /async/slow HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n"
        "\r\n";
    static const char fast_request[] =
        "GET /async/fast HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n"
        "\r\n";
    static const char timeout_request[] =
        "GET /async/timeout HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n"
        "\r\n";
    static const char limited_request[] =
        "POST /async/limited HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Length: 5\r\n"
        "Connection: close\r\n"
        "\r\n"
        "hello";
    static const char file_limited_request[] =
        "POST /async/file-limited HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Length: 5\r\n"
        "Connection: close\r\n"
        "\r\n"
        "hello";
    struct http_server server;
    char slow_response[2048];
    char fast_response[2048];
    char timeout_response[2048];
    char limited_response[2048];
    char file_limited_response[2048];
    double timeout_elapsed = 0.0;
    uint16_t port = 0U;
    int slow_socket;
    double fast_elapsed = 0.0;
    int result = 1;
    if (http_server_init(&server, "async-handler-smoke") != 0)
        return 1;
    if (http_server_set_bind_address(&server, "127.0.0.1") != 0 ||
        http_server_set_port(&server, 0U) != 0 ||
        start_server(&server, &port) != 0 ||
        port == 0U ||
        http_handler_pool_get_free_job_count(&server.handler_pool) !=
            CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_WORKERS +
                CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_QUEUE_CAPACITY)
        goto cleanup;
    slow_socket = connect_loopback(port);
    if (slow_socket < 0 ||
        send(
            slow_socket, slow_request, sizeof(slow_request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(slow_request) - 1U)) {
        if (slow_socket >= 0)
            (void)close(slow_socket);
        goto cleanup;
    }
    {
        struct timespec delay = {0, 30000000L};
        (void)nanosleep(&delay, NULL);
    }
    if (request_marker(
            port, fast_request, sizeof(fast_request) - 1U,
            "{\"code\":1}", fast_response, sizeof(fast_response),
            &fast_elapsed) != 0 ||
        fast_elapsed >= 150.0) {
        fprintf(
            stderr, "fast request blocked by slow handler: %.1f ms\n",
            fast_elapsed);
        (void)close(slow_socket);
        goto cleanup;
    }
    if (request_marker(
            port, file_limited_request,
            sizeof(file_limited_request) - 1U,
            "HTTP/1.1 413 Payload Too Large",
            file_limited_response, sizeof(file_limited_response),
            NULL) != 0) {
        fprintf(
            stderr, "route file limit failed: %s\n",
            file_limited_response);
        goto cleanup;
    }
    if (request_marker(
            port, limited_request, sizeof(limited_request) - 1U,
            "HTTP/1.1 413 Payload Too Large", limited_response,
            sizeof(limited_response), NULL) != 0) {
        fprintf(
            stderr, "route body limit failed: %s\n", limited_response);
        goto cleanup;
    }
    if (request_marker(
            port, timeout_request, sizeof(timeout_request) - 1U,
            "HTTP/1.1 504 Gateway Timeout", timeout_response,
            sizeof(timeout_response), &timeout_elapsed) != 0 ||
        timeout_elapsed >= 500.0) {
        fprintf(
            stderr, "timeout response failed: %.1f ms response=%s\n",
            timeout_elapsed, timeout_response);
        goto cleanup;
    }
    {
        size_t received = 0U;
        while (received + 1U < sizeof(slow_response)) {
            ssize_t size = recv(
                slow_socket, slow_response + received,
                sizeof(slow_response) - 1U - received, 0);
            if (size <= 0)
                break;
            received += (size_t)size;
            slow_response[received] = '\0';
            if (strstr(slow_response, "{\"code\":250}") != NULL)
                break;
        }
        slow_response[received] = '\0';
        (void)close(slow_socket);
        if (strstr(slow_response, "{\"code\":250}") == NULL) {
            fprintf(stderr, "slow response mismatch: %s\n", slow_response);
            goto cleanup;
        }
    }
    {
        int attempt;
        for (attempt = 0; attempt < 200; ++attempt) {
            if (http_server_get_exchange_count(&server) == 0U)
                break;
            {
                struct timespec delay = {0, 1000000L};
                (void)nanosleep(&delay, NULL);
            }
        }
        if (http_server_get_exchange_count(&server) != 0U)
            goto cleanup;
        if (timeout_cancel_seen == 0) {
            fprintf(stderr, "timeout cancellation was not observed\n");
            goto cleanup;
        }
        if (http_handler_pool_get_free_job_count(&server.handler_pool) !=
            CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_WORKERS +
                CONFIG_PKGTOOL_HTTP_SERVER_HANDLER_QUEUE_CAPACITY)
            goto cleanup;
    }
    if (http_server_stop(&server) != 0 ||
        http_server_start(&server, &port) != 0 ||
        request_marker(
            port, fast_request, sizeof(fast_request) - 1U,
            "{\"code\":1}", fast_response, sizeof(fast_response),
            NULL) != 0)
        goto cleanup;
    result = 0;

cleanup:
    if (http_server_get_started(&server) &&
        http_server_stop_force(&server) != 0)
        result = 1;
    if (http_server_release(&server) != 0)
        result = 1;
    return result;
}
