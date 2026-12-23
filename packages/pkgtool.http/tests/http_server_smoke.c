/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_server_smoke.c
 * @brief Verifies multi-server routing and the common HTTP request methods.
 * @note Merged-package test using real loopback TCP.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "http_server.h"
#include "pkgtool_network_port_0.1.0.h"

struct test_state {
    pthread_mutex_t mutex;
    bool get_hook_ok;
    bool post_hook_ok;
    size_t common_method_count;
};

static struct test_state test_state_instance;

/**
 * @brief Prints a failing test stage.
 *
 * @param message Stage description.
 * @param line Source line.
 *
 * @return Always returns 1.
 *
 * @note Keeps smoke failures actionable.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http_server_smoke:%d: %s\n", line, message);
    return 1;
}

/**
 * @brief Sends all bytes on one socket.
 *
 * @param socket_handle Destination socket.
 * @param data Bytes.
 * @param size Byte count.
 *
 * @return Returns 0 on success; -1 on failure.
 *
 * @note Loops over partial sends and EINTR.
 */
static int send_all(int socket_handle, const void *data, size_t size) {
    const unsigned char *bytes = data;
    size_t sent = 0U;
    while (sent < size) {
        ssize_t result = send(socket_handle, bytes + sent, size - sent, MSG_NOSIGNAL);
        if (result > 0) {
            sent += (size_t)result;
        } else if (result < 0 && errno == EINTR) {
            continue;
        } else {
            return -1;
        }
    }
    return 0;
}

/**
 * @brief Opens a loopback client.
 *
 * @param port Destination port.
 *
 * @return Connected socket or -1.
 *
 * @note No DNS is performed.
 */
static int connect_client(uint16_t port) {
    struct sockaddr_in address;
    int socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(socket_handle, (const struct sockaddr *)&address, sizeof(address)) != 0) {
        (void)close(socket_handle);
        return -1;
    }
    return socket_handle;
}

/**
 * @brief Finds a bounded byte sequence.
 *
 * @param data Buffer.
 * @param size Buffer size.
 * @param needle Needle.
 * @param needle_size Needle size.
 *
 * @return Match offset or SIZE_MAX.
 *
 * @note Linear bounded search.
 */
static size_t find_bytes(const unsigned char *data, size_t size, const char *needle,
                         size_t needle_size) {
    size_t index;
    if (needle_size == 0U || size < needle_size)
        return SIZE_MAX;
    for (index = 0U; index + needle_size <= size; ++index) {
        if (memcmp(data + index, needle, needle_size) == 0)
            return index;
    }
    return SIZE_MAX;
}

/**
 * @brief Parses response Content-Length.
 *
 * @param header Header bytes.
 * @param size Header size.
 * @param body_size Output size.
 *
 * @return 0 success; -1 failure.
 *
 * @note Case-insensitive prefix.
 */
static int parse_content_length(const unsigned char *header, size_t size, size_t *body_size) {
    static const char name[] = "content-length:";
    size_t index;
    *body_size = 0U;
    for (index = 0U; index + sizeof(name) - 1U <= size; ++index) {
        size_t offset;
        bool match = true;
        for (offset = 0U; offset < sizeof(name) - 1U; ++offset) {
            unsigned char left = header[index + offset];
            if (left >= 'A' && left <= 'Z')
                left = (unsigned char)(left - 'A' + 'a');
            if (left != (unsigned char)name[offset]) {
                match = false;
                break;
            }
        }
        if (match) {
            char number[32];
            char *end = NULL;
            size_t cursor = index + sizeof(name) - 1U;
            size_t length = 0U;
            unsigned long parsed;
            while (cursor < size && (header[cursor] == ' ' || header[cursor] == '\t'))
                ++cursor;
            while (cursor < size && header[cursor] >= '0' && header[cursor] <= '9' &&
                   length + 1U < sizeof(number)) {
                number[length++] = (char)header[cursor++];
            }
            number[length] = '\0';
            if (length == 0U)
                return -1;
            errno = 0;
            parsed = strtoul(number, &end, 10);
            if (errno != 0 || end == number || *end != '\0')
                return -1;
            *body_size = (size_t)parsed;
            return 0;
        }
    }
    return -1;
}

/**
 * @brief Receives one bounded HTTP response.
 *
 * @param socket_handle Client socket.
 * @param status Output status.
 * @param body Output body.
 * @param body_capacity Body capacity.
 * @param body_size Output body size.
 * @param omit_response_body True for HEAD responses whose body is not transmitted.
 *
 * @return 0 success; -1 failure.
 *
 * @note Supports Content-Length responses only.
 */
static int receive_response(int socket_handle, int *status, char *body, size_t body_capacity,
                            size_t *body_size, bool omit_response_body) {
    unsigned char response[8192];
    size_t received = 0U;
    size_t header_end;
    size_t header_size;
    size_t expected_body;
    int parsed_status;
    for (;;) {
        struct pollfd descriptor = {socket_handle, POLLIN, 0};
        ssize_t result;
        if (poll(&descriptor, 1U, 2000) <= 0)
            return -1;
        result = recv(socket_handle, response + received, sizeof(response) - received, 0);
        if (result <= 0)
            return -1;
        received += (size_t)result;
        header_end = find_bytes(response, received, "\r\n\r\n", 4U);
        if (header_end != SIZE_MAX)
            break;
        if (received == sizeof(response))
            return -1;
    }
    header_size = header_end + 4U;
    if (sscanf((const char *)response, "HTTP/1.1 %d", &parsed_status) != 1 ||
        parse_content_length(response, header_size, &expected_body) != 0 ||
        expected_body > body_capacity || header_size + expected_body > sizeof(response)) {
        return -1;
    }
    if (omit_response_body) {
        struct pollfd descriptor = {socket_handle, POLLIN, 0};
        ssize_t extra;
        if (received != header_size) {
            return -1;
        }
        if (poll(&descriptor, 1U, 100) > 0) {
            extra = recv(socket_handle, body, body_capacity, MSG_DONTWAIT);
            if (extra != 0) {
                return -1;
            }
        }
        body[0] = '\0';
        *status = parsed_status;
        *body_size = 0U;
        (void)close(socket_handle);
        return 0;
    }
    while (received < header_size + expected_body) {
        struct pollfd descriptor = {socket_handle, POLLIN, 0};
        ssize_t result;
        if (poll(&descriptor, 1U, 2000) <= 0)
            return -1;
        result = recv(socket_handle, response + received, sizeof(response) - received, 0);
        if (result <= 0)
            return -1;
        received += (size_t)result;
    }
    memcpy(body, response + header_size, expected_body);
    body[expected_body] = '\0';
    *status = parsed_status;
    *body_size = expected_body;
    (void)close(socket_handle);
    return 0;
}

/**
 * @brief Handles GET /public/hello.
 *
 * @param context Test state.
 * @param exchange Runtime exchange.
 *
 * @return No return value.
 *
 * @note Validates service base path, query and method.
 */
static void get_hello(void *context, struct http_exchange *exchange) {
    static const char response[] = "hello";
    struct test_state *state = context;
    bool valid = strcmp(http_exchange_get_method(exchange), "GET") == 0 &&
                 strcmp(http_exchange_get_path(exchange), "/public/hello") == 0 &&
                 strcmp(http_exchange_get_query(exchange), "name=world") == 0;
    pthread_mutex_lock(&state->mutex);
    state->get_hook_ok = valid;
    pthread_mutex_unlock(&state->mutex);
    (void)http_exchange_set_response(exchange, 200, "text/plain; charset=utf-8",
                                                    response, sizeof(response) - 1U);
}

/**
 * @brief Handles POST /api/echo.
 *
 * @param context Test state.
 * @param exchange Runtime exchange.
 *
 * @return No return value.
 *
 * @note Echoes the request body.
 */
static void post_echo(void *context, struct http_exchange *exchange) {
    struct test_state *state = context;
    size_t body_size = 0U;
    const void *body = http_exchange_get_body(exchange, &body_size);
    bool valid = strcmp(http_exchange_get_method(exchange), "POST") == 0 &&
                 strcmp(http_exchange_get_path(exchange), "/api/echo") == 0 &&
                 body_size == 4U && body != NULL && memcmp(body, "data", 4U) == 0;
    pthread_mutex_lock(&state->mutex);
    state->post_hook_ok = valid;
    pthread_mutex_unlock(&state->mutex);
    (void)http_exchange_set_response(exchange, 201, "application/octet-stream", body,
                                                    body_size);
}

/**
 * @brief Validates one additional HTTP method mapping.
 *
 * @param context Expected method string.
 * @param exchange Runtime exchange.
 *
 * @return No return value.
 *
 * @note HEAD returns a body through the public API so suppression can be verified.
 */
static void common_method(void *context, struct http_exchange *exchange) {
    const char *expected_method = context;
    struct test_state *state = &test_state_instance;
    bool valid = strcmp(http_exchange_get_method(exchange), expected_method) == 0;
    pthread_mutex_lock(&state->mutex);
    if (valid)
        state->common_method_count += 1U;
    pthread_mutex_unlock(&state->mutex);
    if (strcmp(expected_method, "HEAD") == 0) {
        static const char hidden_body[] = "head-body";
        (void)http_exchange_set_response(exchange, 200, "text/plain", hidden_body,
                                                        sizeof(hidden_body) - 1U);
    } else {
        (void)http_exchange_set_response(exchange, 204, "text/plain", NULL, 0U);
    }
}

/**
 * @brief Waits for active exchanges to close.
 *
 * @param server Server handle.
 *
 * @return 0 idle; -1 timeout.
 *
 * @note Waits up to about two seconds.
 */
static int wait_for_idle(struct http_server *server) {
    struct timespec delay = {0, 10000000L};
    size_t attempt;
    for (attempt = 0U; attempt < 200U; ++attempt) {
        if (http_server_get_exchange_count(server) == 0U)
            return 0;
        (void)nanosleep(&delay, NULL);
    }
    return -1;
}

/**
 * @brief Issues one request and validates response.
 *
 * @param port Server port.
 * @param request Raw request.
 * @param request_size Request size.
 * @param omit_response_body True for a HEAD response with no transmitted body.
 * @param expected_status Status.
 * @param expected_body Body.
 * @param expected_size Body size.
 *
 * @return 0 success; -1 mismatch.
 *
 * @note Each request uses a fresh TCP connection.
 */
static int request_once(uint16_t port, const char *request, size_t request_size,
                        bool omit_response_body, int expected_status, const char *expected_body,
                        size_t expected_size) {
    char body[256];
    size_t body_size = 0U;
    int status = 0;
    int client = connect_client(port);
    if (client < 0 || send_all(client, request, request_size) != 0 ||
        receive_response(client, &status, body, sizeof(body), &body_size, omit_response_body) !=
            0 ||
        status != expected_status || body_size != expected_size ||
        memcmp(body, expected_body, expected_size) != 0) {
        fprintf(stderr, "request mismatch: status=%d size=%zu body=%.*s\n", status, body_size,
                (int)body_size, body);
        if (client >= 0)
            (void)close(client);
        return -1;
    }
    return 0;
}

/**
 * @brief Runs the multi-server HTTP smoke.
 *
 * @return 0 success; failure code otherwise.
 *
 * @note Network starts before the HTTP subsystem.
 */
int main(void) {
    static const char get_request[] =
        "GET /public/hello?name=world HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char post_request[] =
        "POST /api/echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4\r\n\r\ndata";
    static const char head_request[] = "HEAD /api/common HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char put_request[] = "PUT /api/common HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char patch_request[] = "PATCH /api/common HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char delete_request[] = "DELETE /api/common HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char options_request[] = "OPTIONS /api/common HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char missing_request[] = "GET /missing HTTP/1.1\r\nHost: localhost\r\n\r\n";
    struct test_state *state = &test_state_instance;
    struct http_server server_storage;
    struct http_server second_storage;
    struct http_server *server = &server_storage;
    struct http_server *second = &second_storage;
    struct http_route *get_connection;
    struct http_route *post_connection;
    struct http_route *head_connection;
    struct http_route *put_connection;
    struct http_route *patch_connection;
    struct http_route *delete_connection;
    struct http_route *options_connection;
    struct http_server_subsystem *owner = NULL;
    uint16_t port = 0U;
    uint16_t second_port = 0U;

    memset(state, 0, sizeof(*state));
    pthread_mutex_init(&state->mutex, NULL);
    if (http_server_init(server, "http-smoke") != 0 ||
        http_server_init(second, "http-smoke-second") != 0)
        return fail("server initialization", __LINE__);
    owner = http_server_get_owner(server);
    if (http_server_get_bind_address(server)[0] != '\0' ||
        http_server_get_port(server) != 8080U ||
        http_server_get_backlog(server) != 100 ||
        http_server_get_connection_timeout_ms(server) != 20000U ||
        http_server_set_bind_address(server, "127.0.0.1") != 0 ||
        http_server_set_port(server, 0U) != 0 ||
        http_server_set_backlog(server, 8) != 0 ||
        http_server_set_connection_timeout_ms(server, 2500U) != 0 ||
        http_server_get_connection_timeout_ms(server) != 2500U ||
        http_server_start(server, &port) != 0 || port == 0U ||
        http_server_set_bind_address(second, "127.0.0.1") != 0 ||
        http_server_set_port(second, 0U) != 0 ||
        http_server_start(second, &second_port) != 0 || second_port == 0U ||
        http_server_subsystem_get_server_count(owner) != 2U) {
        return fail("server configuration", __LINE__);
    }
    get_connection =
        http_server_route_request(server, get_hello, "/hello", "GET", state);
    post_connection =
        http_server_route_request(server, post_echo, "/echo", "POST", state);
    head_connection =
        http_server_route_request(server, common_method, "/common", "HEAD", "HEAD");
    put_connection =
        http_server_route_request(server, common_method, "/common", "PUT", "PUT");
    patch_connection =
        http_server_route_request(server, common_method, "/common", "PATCH", "PATCH");
    delete_connection = http_server_route_request(server, common_method, "/common",
                                                               "DELETE", "DELETE");
    options_connection = http_server_route_request(server, common_method, "/common",
                                                                "OPTIONS", "OPTIONS");
    if (get_connection == NULL || post_connection == NULL || head_connection == NULL ||
        put_connection == NULL || patch_connection == NULL || delete_connection == NULL ||
        options_connection == NULL ||
        http_route_set_base_path(get_connection, "/public") != 0 ||
        http_route_set_base_path(post_connection, "/api") != 0 ||
        http_route_set_base_path(head_connection, "/api") != 0 ||
        http_route_set_base_path(put_connection, "/api") != 0 ||
        http_route_set_base_path(patch_connection, "/api") != 0 ||
        http_route_set_base_path(delete_connection, "/api") != 0 ||
        http_route_set_base_path(options_connection, "/api") != 0 ||
        http_route_set_name(get_connection, "hello") != 0 ||
        http_route_set_content_type(post_connection,
                                                        "application/octet-stream") != 0 ||
        http_route_set_timeout_ms(post_connection, 2000U) != 0 ||
        http_route_set_priority(post_connection, 5) != 0 ||
        http_server_get_route_count(server) != 7U) {
        return fail("route mapping", __LINE__);
    }
    if (request_once(port, get_request, sizeof(get_request) - 1U, false, 200, "hello", 5U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("GET request", __LINE__);
    }
    if (request_once(port, post_request, sizeof(post_request) - 1U, false, 201, "data", 4U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("POST request", __LINE__);
    }
    if (request_once(port, head_request, sizeof(head_request) - 1U, true, 200, "", 0U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("HEAD request", __LINE__);
    }
    if (request_once(port, put_request, sizeof(put_request) - 1U, false, 204, "", 0U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("PUT request", __LINE__);
    }
    if (request_once(port, patch_request, sizeof(patch_request) - 1U, false, 204, "", 0U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("PATCH request", __LINE__);
    }
    if (request_once(port, delete_request, sizeof(delete_request) - 1U, false, 204, "", 0U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("DELETE request", __LINE__);
    }
    if (request_once(port, options_request, sizeof(options_request) - 1U, false, 204, "", 0U) !=
            0 ||
        wait_for_idle(server) != 0) {
        return fail("OPTIONS request", __LINE__);
    }
    if (request_once(port, missing_request, sizeof(missing_request) - 1U, false, 404, "Not Found",
                     9U) != 0 ||
        wait_for_idle(server) != 0) {
        return fail("missing route", __LINE__);
    }
    pthread_mutex_lock(&state->mutex);
    if (!state->get_hook_ok || !state->post_hook_ok || state->common_method_count != 5U) {
        pthread_mutex_unlock(&state->mutex);
        return fail("hook validation", __LINE__);
    }
    pthread_mutex_unlock(&state->mutex);
    if (http_server_subsystem_debug_check(owner) != 0 ||
        http_server_stop(server) != 0 ||
        http_server_stop(second) != 0 || http_server_release(server) != 0 ||
        http_server_release(second) != 0 ||
        http_server_subsystem_get_server_count(owner) != 0U) {
        return fail("server release", __LINE__);
    }
    pthread_mutex_destroy(&state->mutex);
    return 0;
}
