/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_application_smoke.c
 * @brief Verifies high-level route registration over a real loopback HTTP server.
 * @note The test uses no exchange, parser or server internals.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "http_server.h"

struct ping_response {
    _Alignas(8) int64_t code;
    _Alignas(8) char message[32];
};

struct file_response {
    _Alignas(8) struct http_file *file;
};

struct cookie_response {
    _Alignas(8) struct http_cookie *cookie;
};

struct header_response {
    _Alignas(8) int64_t code;
    _Alignas(8) struct http_header *headers;
};

struct trailer_response {
    _Alignas(8) int64_t code;
    _Alignas(8) struct http_header *trailers;
};

struct file_etag_response {
    _Alignas(8) struct http_file *file;
    _Alignas(8) struct http_header *headers;
};

struct file_trailer_response {
    _Alignas(8) struct http_file *file;
    _Alignas(8) struct http_header *trailers;
};

static struct http_server *test_server;
#define CONCURRENT_REQUEST_COUNT 96U
static _Atomic int end_calls;
static _Atomic int post_end_calls;
static _Atomic int business_end_calls;
static _Atomic int file_end_calls;
static _Atomic int retain_end_calls;
static _Atomic int cookie_end_calls;
static _Atomic int header_end_calls;
static _Atomic int trailer_end_calls;
static _Atomic int etag_end_calls;
static _Atomic int file_trailer_end_calls;
static _Atomic int path_end_calls;

static int request_ping(uint16_t port);
static int receive_one_response(
    int socket_handle, char *response, size_t capacity,
    size_t *response_size);

struct concurrent_request_case {
    uint16_t port;
    int result;
};

/**
 * @brief Runs one independent concurrent HTTP request.
 *
 * @param argument Concurrent request case.
 * @return NULL.
 */
static void *concurrent_request_run(void *argument) {
    struct concurrent_request_case *test =
        (struct concurrent_request_case *)argument;
    test->result = request_ping(test->port);
    return NULL;
}

/**
 * @brief Verifies the path template matcher independently from HTTP dispatch.
 *
 * @return 0 on success; 1 on failure.
 */
static int test_path_parameter_match(void) {
    struct http_path_parameter parameters;
    const char *value;
    size_t length;
    int matched = http_path_parameter_match(
        &parameters, "/api/path/{user}/{value}", "/api/path/alice/42",
        NULL);
    if (matched != 1 ||
        http_path_parameter_count(&parameters) != 2U ||
        http_path_parameter_get(
            &parameters, "user", &value, &length) != 1 ||
        length != 5U || memcmp(value, "alice", 5U) != 0 ||
        http_path_parameter_get(
            &parameters, "value", &value, &length) != 1 ||
        length != 2U || memcmp(value, "42", 2U) != 0) {
        (void)http_path_parameter_release(&parameters);
        return 1;
    }
    return http_path_parameter_release(&parameters) == 0 ? 0 : 1;
}
static _Atomic int log_calls;
static _Atomic int log_id_errors;

/**
 * @brief Records completed-request logger invocations.
 */
static void test_log_callback(
    void *context, const char *request_id, const char *method,
    const char *path, int status, uint64_t response_bytes) {
    (void)context;
    (void)method;
    (void)path;
    (void)response_bytes;
    if (request_id == NULL || strncmp(request_id, "req-", 4U) != 0 ||
        status < 100 || status > 599)
        (void)atomic_fetch_add(&log_id_errors, 1);
    (void)atomic_fetch_add(&log_calls, 1);
}
static _Atomic(struct http_file *) retained_file;

/**
 * @brief Produces one simple response structure.
 *
 * @param argc Argument count.
 * @param argv Arguments.
 * @param response_count Response count.
 *
 * @return Allocated response or NULL.
 */
static void *ping_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)status;
    struct ping_response *response;
    (void)argc;
    (void)argv;
    response = (struct ping_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->code = 200;
    memcpy(response->message, "pong", sizeof("pong"));
    *response_count = 1;
    return response;
}

/**
 * @brief Ends one ping response.
 *
 * @param response Returned allocation.
 *
 * @return Returns 0.
 */
static int ping_end(void *response) {
    (void)atomic_fetch_add(&end_calls, 1);
    free(response);
    return 0;
}

/**
 * @brief Produces one POST echo response from argv.
 *
 * @param argc Argument count.
 * @param argv Parsed arguments.
 * @param response_count Response count.
 *
 * @return Allocated response or NULL.
 */
static void *echo_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)status;
    struct ping_response *response;
    int64_t value;
    if (argc != 1 || argv == NULL)
        return NULL;
    memcpy(&value, &argv[0].data, sizeof(value));
    response = (struct ping_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->code = value;
    memcpy(response->message, "post", sizeof("post"));
    *response_count = 1;
    return response;
}

/**
 * @brief Ends one POST response.
 *
 * @param response Returned allocation.
 *
 * @return Returns 0.
 */
static int echo_end(void *response) {
    (void)atomic_fetch_add(&post_end_calls, 1);
    free(response);
    return 0;
}

/**
 * @brief Produces one business error with a custom HTTP status.
 */
static void *business_status_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct ping_response *response;
    int64_t requested;
    if (argc != 1 || argv == NULL || response_count == NULL ||
        status == NULL)
        return NULL;
    memcpy(&requested, &argv[0].data, sizeof(requested));
    if (requested != 401 && requested != 403 && requested != 404)
        return NULL;
    if (pkgtool_http_status_set_code(status, (int)requested) != 0)
        return NULL;
    response = (struct ping_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->code = requested;
    memcpy(response->message, "error", sizeof("error"));
    *response_count = 1;
    return response;
}

/**
 * @brief Releases one business error response.
 */
static int business_status_end(void *response) {
    (void)atomic_fetch_add(&business_end_calls, 1);
    free(response);
    return 0;
}

/**
 * @brief Handles one route with string and numeric path parameters.
 */
static void *path_parameter_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct ping_response *response;
    const char *name;
    int64_t value;
    (void)status;
    if (argc != 2 || argv == NULL || response_count == NULL)
        return NULL;
    name = (const char *)(uintptr_t)argv[0].data;
    memcpy(&value, &argv[1].data, sizeof(value));
    if (name == NULL || strcmp(name, "alice") != 0 || value != 42)
        return NULL;
    response = (struct ping_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->code = value;
    memcpy(response->message, "alice", sizeof("alice"));
    *response_count = 1;
    return response;
}

/**
 * @brief Cleans one path-parameter response.
 */
static int path_parameter_end(void *response) {
    (void)atomic_fetch_add(&path_end_calls, 1);
    free(response);
    return 0;
}

/**
 * @brief Reads request cookie pairs and returns a user-owned cookie object.
 */
static void *cookie_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct http_cookie *request_cookie;
    struct http_cookie *response_cookie;
    struct cookie_response *response;
    const char *value;
    size_t length;
    (void)status;
    if (argc != 1 || argv == NULL || response_count == NULL)
        return NULL;
    request_cookie = (struct http_cookie *)(uintptr_t)argv[0].data;
    if (request_cookie == NULL || argv[0].length != 2U ||
        http_cookie_count(request_cookie) != 2U ||
        http_cookie_get(
            request_cookie, "session", &value, &length) != 1 ||
        length != 5U || memcmp(value, "alice", 5U) != 0 ||
        http_cookie_get(
            request_cookie, "theme", &value, &length) != 1 ||
        length != 4U || memcmp(value, "dark", 4U) != 0)
        return NULL;
    response_cookie = (struct http_cookie *)calloc(1U, sizeof(*response_cookie));
    if (response_cookie == NULL)
        return NULL;
    if (http_cookie_init(response_cookie) != 0 ||
        http_cookie_set(response_cookie, "session", "alice") != 0 ||
        http_cookie_set(response_cookie, "theme", "dark") != 0 ||
        http_cookie_set(response_cookie, "temporary", "x") != 0 ||
        http_cookie_remove(response_cookie, "temporary") != 0 ||
        http_cookie_has(response_cookie, "temporary") != 0 ||
        http_cookie_get_value(response_cookie) == NULL ||
        http_cookie_set(response_cookie, "bad=key", "x") == 0 ||
        http_cookie_set(
            response_cookie, "injected", "x\r\nX-Bad: yes") == 0) {
        (void)http_cookie_release(response_cookie);
        free(response_cookie);
        return NULL;
    }
    response = (struct cookie_response *)calloc(1U, sizeof(*response));
    if (response == NULL) {
        (void)http_cookie_release(response_cookie);
        free(response_cookie);
        return NULL;
    }
    response->cookie = response_cookie;
    *response_count = 1;
    return response;
}

/**
 * @brief Cleans one user-owned response cookie.
 */
static int cookie_end(void *pointer) {
    struct cookie_response *response = (struct cookie_response *)pointer;
    (void)atomic_fetch_add(&cookie_end_calls, 1);
    if (response != NULL && response->cookie != NULL) {
        (void)http_cookie_release(response->cookie);
        free(response->cookie);
    }
    free(response);
    return 0;
}

/**
 * @brief Returns one response with custom headers and overridden Content-Type.
 */
static void *header_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct http_header *headers;
    struct header_response *response;
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL)
        return NULL;
    headers = (struct http_header *)calloc(1U, sizeof(*headers));
    if (headers == NULL)
        return NULL;
    if (http_header_init(headers) != 0 ||
        http_header_set(headers, "X-Pkgtool-Test", "yes") != 0 ||
        http_header_set(headers, "Cache-Control", "no-store") != 0 ||
        http_header_set(
            headers, "Content-Type",
            "application/vnd.pkgtool+json") != 0 ||
        http_header_set(headers, "Content-Length", "1") == 0) {
        (void)http_header_release(headers);
        free(headers);
        return NULL;
    }
    response = (struct header_response *)calloc(1U, sizeof(*response));
    if (response == NULL) {
        (void)http_header_release(headers);
        free(headers);
        return NULL;
    }
    response->code = 202;
    response->headers = headers;
    *response_count = 1;
    return response;
}

/**
 * @brief Returns one redirect with a user-owned Location header.
 */
static void *redirect_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct http_header *headers;
    struct header_response *response;
    (void)argc;
    (void)argv;
    if (response_count == NULL || status == NULL ||
        pkgtool_http_status_set_code(status, 302) != 0)
        return NULL;
    headers = (struct http_header *)calloc(1U, sizeof(*headers));
    if (headers == NULL)
        return NULL;
    if (http_header_init(headers) != 0 ||
        http_header_set(headers, "Location", "/api/ping") != 0) {
        (void)http_header_release(headers);
        free(headers);
        return NULL;
    }
    response = (struct header_response *)calloc(1U, sizeof(*response));
    if (response == NULL) {
        (void)http_header_release(headers);
        free(headers);
        return NULL;
    }
    response->code = 302;
    response->headers = headers;
    *response_count = 1;
    return response;
}

/**
 * @brief Releases one user-owned response header collection.
 */
static int header_end(void *pointer) {
    struct header_response *response = (struct header_response *)pointer;
    (void)atomic_fetch_add(&header_end_calls, 1);
    if (response != NULL && response->headers != NULL) {
        (void)http_header_release(response->headers);
        free(response->headers);
    }
    free(response);
    return 0;
}

/**
 * @brief Returns one response with HTTP/1.1 trailing fields.
 *
 * @param argc Argument count.
 * @param argv Arguments.
 * @param response_count Response count.
 * @param status Framework-owned response status.
 * @return Allocated response or NULL.
 */
static void *trailer_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct http_header *trailers;
    struct trailer_response *response;
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL)
        return NULL;
    trailers = (struct http_header *)calloc(1U, sizeof(*trailers));
    if (trailers == NULL)
        return NULL;
    if (http_header_init(trailers) != 0 ||
        http_header_set(trailers, "X-Pkgtool-Checksum", "1234") != 0 ||
        http_header_set(trailers, "X-Pkgtool-Complete", "yes") != 0) {
        (void)http_header_release(trailers);
        free(trailers);
        return NULL;
    }
    response = (struct trailer_response *)calloc(1U, sizeof(*response));
    if (response == NULL) {
        (void)http_header_release(trailers);
        free(trailers);
        return NULL;
    }
    response->code = 17;
    response->trailers = trailers;
    *response_count = 1;
    return response;
}

/**
 * @brief Releases one user-owned trailer response.
 *
 * @param pointer Response allocation.
 * @return 0 on success; otherwise release status.
 */
static int trailer_end(void *pointer) {
    struct trailer_response *response =
        (struct trailer_response *)pointer;
    int result = 0;
    (void)atomic_fetch_add(&trailer_end_calls, 1);
    if (response != NULL && response->trailers != NULL) {
        result = http_header_release(response->trailers);
        free(response->trailers);
    }
    free(response);
    return result;
}

/**
 * @brief Returns one file response with trailing fields.
 *
 * @param argc Argument count.
 * @param argv Arguments.
 * @param response_count Response count.
 * @param status Framework-owned response status.
 * @return Allocated response or NULL.
 */
static void *file_trailer_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    static const char body[] = "file-trailer-body";
    struct http_file *file;
    struct http_header *trailers;
    struct file_trailer_response *response;
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL || test_server == NULL)
        return NULL;
    file = http_server_request_file(test_server);
    trailers = (struct http_header *)calloc(1U, sizeof(*trailers));
    response = (struct file_trailer_response *)calloc(1U, sizeof(*response));
    if (file == NULL || trailers == NULL || response == NULL)
        goto failed;
    if (http_file_write(
            file, 0U, body, sizeof(body) - 1U, NULL) != 0 ||
        http_header_init(trailers) != 0 ||
        http_header_set(trailers, "X-Pkgtool-Checksum", "file-1234") != 0)
        goto failed;
    response->file = file;
    response->trailers = trailers;
    *response_count = 1;
    return response;

failed:
    if (file != NULL)
        (void)http_server_release_file(test_server, file);
    if (trailers != NULL) {
        (void)http_header_release(trailers);
        free(trailers);
    }
    free(response);
    return NULL;
}

/**
 * @brief Releases one file/trailer response.
 *
 * @param pointer Response allocation.
 * @return 0 on success; otherwise release status.
 */
static int file_trailer_end(void *pointer) {
    struct file_trailer_response *response =
        (struct file_trailer_response *)pointer;
    int result = 0;
    (void)atomic_fetch_add(&file_trailer_end_calls, 1);
    if (response != NULL && response->file != NULL)
        result = http_server_release_file(test_server, response->file);
    if (response != NULL && response->trailers != NULL) {
        (void)http_header_release(response->trailers);
        free(response->trailers);
    }
    free(response);
    return result;
}

/**
 * @brief Returns one ETag-bearing file response.
 */
static void *file_etag_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    static const char body[] = "etag-file-body";
    struct file_etag_response *response;
    struct http_file *file;
    struct http_header *headers;
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL || test_server == NULL)
        return NULL;
    file = http_server_request_file(test_server);
    headers = (struct http_header *)calloc(1U, sizeof(*headers));
    response = (struct file_etag_response *)calloc(1U, sizeof(*response));
    if (file == NULL || headers == NULL || response == NULL)
        goto failed;
    if (http_file_write(
            file, 0U, body, sizeof(body) - 1U, NULL) != 0 ||
        http_header_init(headers) != 0 ||
        http_header_set(headers, "ETag", "\"v1\"") != 0 ||
        http_header_set(
            headers, "Content-Disposition",
            "attachment; filename=\"etag.txt\"") != 0)
        goto failed;
    response->file = file;
    response->headers = headers;
    *response_count = 1;
    return response;

failed:
    if (file != NULL)
        (void)http_server_release_file(test_server, file);
    if (headers != NULL) {
        (void)http_header_release(headers);
        free(headers);
    }
    free(response);
    return NULL;
}

/**
 * @brief Cleans one ETag file response.
 */
static int file_etag_end(void *pointer) {
    struct file_etag_response *response =
        (struct file_etag_response *)pointer;
    int result = 0;
    (void)atomic_fetch_add(&etag_end_calls, 1);
    if (response != NULL && response->file != NULL)
        result = http_server_release_file(test_server, response->file);
    if (response != NULL && response->headers != NULL) {
        (void)http_header_release(response->headers);
        free(response->headers);
    }
    free(response);
    return result;
}

/**
 * @brief Echoes one framework-created upload file into one user-owned file.
 */
static void *file_echo_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct http_file *request_file;
    struct http_file *response_file;
    struct file_response *response;
    unsigned char *data;
    size_t input_size;
    size_t count = 0U;
    (void)status;
    if (argc != 1 || argv == NULL || response_count == NULL ||
        test_server == NULL)
        return NULL;
    request_file = (struct http_file *)(uintptr_t)argv[0].data;
    if (request_file == NULL || argv[0].length > (uint64_t)SIZE_MAX)
        return NULL;
    errno = 0;
    if (http_file_write(request_file, 0U, "x", 1U, NULL) == 0 ||
        errno != EACCES)
        return NULL;
    input_size = (size_t)argv[0].length;
    data = (unsigned char *)malloc(input_size == 0U ? 1U : input_size);
    if (data == NULL)
        return NULL;
    if (http_file_read(
            request_file, 0U, data, input_size, &count) != 0 ||
        count != input_size) {
        free(data);
        return NULL;
    }
    response_file = http_server_request_file(test_server);
    if (response_file == NULL ||
        http_file_write(
            response_file, 0U, data, input_size, NULL) != 0) {
        if (response_file != NULL)
            (void)http_server_release_file(test_server, response_file);
        free(data);
        return NULL;
    }
    free(data);
    response = (struct file_response *)calloc(1U, sizeof(*response));
    if (response == NULL) {
        (void)http_server_release_file(test_server, response_file);
        return NULL;
    }
    response->file = response_file;
    *response_count = 1;
    return response;
}

/**
 * @brief Cleans one file response and its user-owned http_file.
 */
static int file_echo_end(void *pointer) {
    struct file_response *response = (struct file_response *)pointer;
    int result = 0;
    (void)atomic_fetch_add(&file_end_calls, 1);
    if (response != NULL && response->file != NULL)
        result = http_server_release_file(test_server, response->file);
    free(response);
    return result;
}

/**
 * @brief Produces a 10 MiB file response beyond the JSON response buffer.
 */
static void *large_file_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    const size_t size = 10U * 1024U * 1024U;
    struct file_response *response;
    struct http_file *file;
    unsigned char *data;
    (void)status;
    (void)argv;
    if (argc != 0 || response_count == NULL || test_server == NULL)
        return NULL;
    data = (unsigned char *)malloc(size);
    if (data == NULL)
        return NULL;
    memset(data, 0x4c, size);
    data[size - 1U] = 0x5aU;
    file = http_server_request_file(test_server);
    if (file == NULL ||
        http_file_write(file, 0U, data, size, NULL) != 0) {
        if (file != NULL)
            (void)http_server_release_file(test_server, file);
        free(data);
        return NULL;
    }
    free(data);
    response = (struct file_response *)calloc(1U, sizeof(*response));
    if (response == NULL) {
        (void)http_server_release_file(test_server, file);
        return NULL;
    }
    response->file = file;
    *response_count = 1;
    return response;
}

/**
 * @brief Returns one file while intentionally retaining ownership.
 */
static void *file_retain_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    static const char body[] = "retained-file";
    struct file_response *response;
    struct http_file *file;
    (void)argv;
    (void)status;
    if (argc != 0 || response_count == NULL || test_server == NULL)
        return NULL;
    file = atomic_load(&retained_file);
    if (file == NULL) {
        file = http_server_request_file(test_server);
        if (file == NULL)
            return NULL;
        if (http_file_write(
                file, 0U, body, sizeof(body) - 1U, NULL) != 0) {
            (void)http_server_release_file(test_server, file);
            return NULL;
        }
        atomic_store(&retained_file, file);
    }
    response = (struct file_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->file = file;
    *response_count = 1;
    return response;
}

/**
 * @brief Frees only the response wrapper and deliberately keeps the file.
 */
static int file_retain_end(void *pointer) {
    (void)atomic_fetch_add(&retain_end_calls, 1);
    free(pointer);
    return 0;
}

/**
 * @brief Reuses the previously retained user-owned file.
 */
static void *file_reuse_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct file_response *response;
    struct http_file *file;
    (void)argv;
    (void)status;
    if (argc != 0 || response_count == NULL)
        return NULL;
    response = (struct file_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    file = atomic_exchange(&retained_file, NULL);
    if (file == NULL) {
        free(response);
        return NULL;
    }
    response->file = file;
    *response_count = 1;
    return response;
}

/**
 * @brief Releases the retained response file from the final end hook.
 */
static int file_reuse_end(void *pointer) {
    struct file_response *response = (struct file_response *)pointer;
    int result = 0;
    (void)atomic_fetch_add(&retain_end_calls, 1);
    if (response != NULL && response->file != NULL) {
        result = http_server_release_file(test_server, response->file);
    }
    free(response);
    return result;
}

/**
 * @brief Sends one loopback HTTP request and verifies the response body.
 *
 * @param port Server port.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int request_ping(uint16_t port) {
    static const char request[] =
        "GET /api/ping HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";
    struct sockaddr_in address;
    char response[2048];
    size_t received = 0U;
    int socket_handle;
    int selected;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(socket_handle, request, sizeof(request) - 1U, MSG_NOSIGNAL) !=
            (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    {
        struct pollfd descriptor = {socket_handle, POLLIN, 0};
        selected = poll(&descriptor, 1U, 3000);
    }
    if (selected <= 0) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t result = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (result <= 0)
            break;
        received += (size_t)result;
        response[received] = '\0';
        if (strstr(response, "{\"code\":200,\"message\":\"pong\"}") != NULL)
            break;
        if (received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200") == NULL ||
           strstr(response, "{\"code\":200,\"message\":\"pong\"}") == NULL ||
           strstr(response, "Date: ") == NULL ||
           strstr(response, "X-Request-Id: req-") == NULL
        ? 1 : 0;
}

/**
 * @brief Opens one idle keep-alive connection after a completed request.
 *
 * @param port Server port.
 * @return Connected socket descriptor on success; -1 on failure.
 */
static int request_open_idle_keep_alive(uint16_t port) {
    static const char request[] =
        "GET /api/ping HTTP/1.1\r\nHost: localhost\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t response_size = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return -1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return -1;
    }
    response[response_size] = '\0';
    if (strstr(response, "HTTP/1.1 200 OK") == NULL ||
        strstr(response, "Connection: keep-alive\r\n") == NULL) {
        (void)close(socket_handle);
        return -1;
    }
    return socket_handle;
}

/**
 * @brief Verifies that reactor idle timeout closes an unused keep-alive socket.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_verify_idle_timeout(uint16_t port) {
    struct pollfd descriptor;
    char byte;
    int socket_handle = request_open_idle_keep_alive(port);
    if (socket_handle < 0)
        return 1;
    descriptor.fd = socket_handle;
    descriptor.events = POLLIN;
    descriptor.revents = 0;
    if (poll(&descriptor, 1U, 2500) <= 0) {
        (void)close(socket_handle);
        return 1;
    }
    if (recv(socket_handle, &byte, 1U, 0) > 0) {
        (void)close(socket_handle);
        return 1;
    }
    (void)close(socket_handle);
    return 0;
}

/**
 * @brief Receives exactly one Content-Length framed HTTP response.
 *
 * @param socket_handle Connected stream socket.
 * @param response Response buffer.
 * @param capacity Buffer capacity.
 * @param response_size Output complete response size.
 * @return 0 on success; 1 on framing failure.
 */
static int receive_one_response(
    int socket_handle, char *response, size_t capacity,
    size_t *response_size) {
    size_t received = 0U;
    char *header_end;
    size_t header_size;
    size_t body_size = 0U;
    if (response == NULL || capacity == 0U || response_size == NULL)
        return 1;
    response[0] = '\0';
    while (received + 1U < capacity) {
        ssize_t size = recv(
            socket_handle, response + received,
            capacity - 1U - received, 0);
        if (size <= 0)
            return 1;
        received += (size_t)size;
        response[received] = '\0';
        header_end = strstr(response, "\r\n\r\n");
        if (header_end == NULL)
            continue;
        header_size = (size_t)(header_end + 4 - response);
        if (body_size == 0U) {
            char *length = strstr(response, "Content-Length: ");
            if (length == NULL)
                return 1;
            if (sscanf(length, "Content-Length: %zu", &body_size) != 1)
                return 1;
        }
        if (received >= header_size + body_size) {
            *response_size = header_size + body_size;
            return 0;
        }
    }
    return 1;
}

/**
 * @brief Sends two sequential requests over one persistent connection.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_keep_alive_sequence(uint16_t port) {
    static const char first[] =
        "GET /api/ping HTTP/1.1\r\nHost: localhost\r\n\r\n";
    static const char second[] =
        "GET /api/ping HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: keep-alive\r\n"
        "Connection: close\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t response_size = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, first, sizeof(first) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(first) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    if (strstr(response, "HTTP/1.1 200 OK") == NULL ||
        strstr(response, "Connection: keep-alive\r\n") == NULL ||
        strstr(response, "X-Request-Id: req-") == NULL) {
        (void)close(socket_handle);
        return 1;
    }
    if (send(
            socket_handle, second, sizeof(second) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(second) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200 OK") == NULL ||
           strstr(response, "Connection: close\r\n") == NULL ||
           strstr(response, "{\"code\":200,\"message\":\"pong\"}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies explicit HTTP/1.0 keep-alive compatibility.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_http10_keep_alive(uint16_t port) {
    static const char first[] =
        "GET /api/ping HTTP/1.0\r\n"
        "Host: localhost\r\n"
        "Connection: keep-alive\r\n\r\n";
    static const char second[] =
        "GET /api/ping HTTP/1.0\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t response_size = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, first, sizeof(first) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(first) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    if (strstr(response, "HTTP/1.0 200 OK") == NULL ||
        strstr(response, "Connection: keep-alive\r\n") == NULL) {
        (void)close(socket_handle);
        return 1;
    }
    if (send(
            socket_handle, second, sizeof(second) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(second) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.0 200 OK") == NULL ||
           strstr(response, "Connection: close\r\n") == NULL
        ? 1 : 0;
}

/**
 * @brief Runs the configured number of simultaneous loopback requests.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_concurrent_ping(uint16_t port) {
    struct concurrent_request_case cases[CONCURRENT_REQUEST_COUNT];
    pthread_t threads[CONCURRENT_REQUEST_COUNT];
    size_t index;
    size_t created = 0U;
    int result = 0;
    for (index = 0U; index < CONCURRENT_REQUEST_COUNT; ++index) {
        cases[index].port = port;
        cases[index].result = 1;
        if (pthread_create(
                &threads[index], NULL, concurrent_request_run,
                &cases[index]) != 0) {
            result = 1;
            break;
        }
        ++created;
    }
    for (index = 0U; index < created; ++index) {
        (void)pthread_join(threads[index], NULL);
        if (cases[index].result != 0)
            result = 1;
    }
    return result;
}

/**
 * @brief Sends one loopback POST request and verifies the response body.
 *
 * @param port Server port.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int request_post(uint16_t port) {
    static const char body[] = "{\"value\":7}";
    char request[512];
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int request_length;
    int socket_handle;
    request_length = snprintf(
        request, sizeof(request),
        "POST /api/echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "\r\n"
        "%s",
        sizeof(body) - 1U, body);
    if (request_length <= 0 ||
        (size_t)request_length >= sizeof(request))
        return 1;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != request_length) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t result = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (result <= 0)
            break;
        received += (size_t)result;
        response[received] = '\0';
        if (strstr(response, "{\"code\":7,\"message\":\"post\"}") != NULL)
            break;
        if (received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200") == NULL ||
           strstr(response, "{\"code\":7,\"message\":\"post\"}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies Expect: 100-continue before a request body is transmitted.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_expect_continue(uint16_t port) {
    static const char headers[] =
        "POST /api/echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: 11\r\n"
        "Expect: 100-continue\r\n"
        "Connection: close\r\n"
        "\r\n";
    static const char body[] = "{\"value\":8}";
    char interim[128];
    char response[2048];
    struct sockaddr_in address;
    size_t interim_size = 0U;
    size_t response_size = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, headers, sizeof(headers) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(headers) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    while (interim_size + 1U < sizeof(interim)) {
        ssize_t size = recv(
            socket_handle, interim + interim_size,
            sizeof(interim) - 1U - interim_size, 0);
        if (size <= 0)
            break;
        interim_size += (size_t)size;
        interim[interim_size] = '\0';
        if (strstr(interim, "\r\n\r\n") != NULL)
            break;
    }
    interim[interim_size] = '\0';
    if (interim_size != sizeof("HTTP/1.1 100 Continue\r\n\r\n") - 1U ||
        memcmp(
            interim, "HTTP/1.1 100 Continue\r\n\r\n",
            interim_size) != 0 ||
        send(
            socket_handle, body, sizeof(body) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(body) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        fprintf(
            stderr, "Expect interim: %s\nExpect final: %.*s\n",
            interim, (int)response_size, response);
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    (void)close(socket_handle);
    if (strstr(response, "HTTP/1.1 200 OK") == NULL ||
        strstr(response, "Connection: close\r\n") == NULL ||
        strstr(response, "{\"code\":8,\"message\":\"post\"}") == NULL) {
        fprintf(stderr, "Expect final response: %s\n", response);
        return 1;
    }
    return 0;
}

/**
 * @brief Verifies that an unsupported expectation fails before body transfer.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_expect_unsupported(uint16_t port) {
    static const char request[] =
        "POST /api/echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Length: 11\r\n"
        "Expect: pkgtool-unknown\r\n"
        "\r\n";
    char response[1024];
    struct sockaddr_in address;
    size_t response_size = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 417 Expectation Failed") == NULL ||
           strstr(response, "Connection: close\r\n") == NULL ||
           strstr(response, "\r\n\r\nExpectation Failed") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies path-template matching and typed path parameters.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_path_parameters(uint16_t port) {
    static const char request[] =
        "GET /api/path/alice/42 HTTP/1.1\r\n"
        "Host: localhost\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "{\"code\":42,\"message\":\"alice\"}") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    if (strstr(response, "{\"code\":42,\"message\":\"alice\"}") == NULL)
        fprintf(stderr, "path parameter response: %s\n", response);
    return strstr(response, "HTTP/1.1 200 OK") == NULL ||
           strstr(response, "{\"code\":42,\"message\":\"alice\"}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies request Cookie parsing and response Set-Cookie output.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_cookie(uint16_t port) {
    static const char request[] =
        "GET /api/cookie HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Cookie: session=alice; theme=dark\r\n"
        "\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "\r\n\r\n{}") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200") == NULL ||
           strstr(response, "Set-Cookie: session=alice\r\n") == NULL ||
           strstr(response, "Set-Cookie: theme=dark\r\n") == NULL ||
           strstr(response, "\r\n\r\n{}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies custom response headers and Content-Type override.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_headers(uint16_t port) {
    static const char request[] =
        "GET /api/headers HTTP/1.1\r\nHost: localhost\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "{\"code\":202}") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200") == NULL ||
           strstr(
               response,
               "Content-Type: application/vnd.pkgtool+json") == NULL ||
           strstr(response, "X-Pkgtool-Test: yes\r\n") == NULL ||
           strstr(response, "Cache-Control: no-store\r\n") == NULL ||
           strstr(response, "{\"code\":202}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies HTTP/1.1 chunked framing and trailing response fields.
 *
 * @param port Server port.
 * @param path Request path.
 * @param expected_chunk Expected chunk and trailing section.
 * @return 0 on success; 1 on failure.
 */
static int request_http1_trailers(
    uint16_t port, const char *path, const char *expected_chunk) {
    char request[256];
    char response[4096];
    struct sockaddr_in address;
    size_t received = 0U;
    int request_length;
    int socket_handle;
    if (path == NULL || expected_chunk == NULL)
        return 1;
    request_length = snprintf(
        request, sizeof(request),
        "GET %s HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n"
        "\r\n",
        path);
    if (request_length <= 0 ||
        (size_t)request_length >= sizeof(request))
        return 1;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != request_length) {
        (void)close(socket_handle);
        return 1;
    }
    while (received + 1U < sizeof(response)) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, expected_chunk) != NULL)
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    if (strstr(response, "HTTP/1.1 200 OK") == NULL ||
        strstr(response, "Transfer-Encoding: chunked\r\n") == NULL ||
        strstr(response, "Content-Length:") != NULL ||
        strstr(response, expected_chunk) == NULL) {
        fprintf(
            stderr, "HTTP/1.1 trailer response for %s:\n%s\n",
            path, response);
        return 1;
    }
    return 0;
}

/**
 * @brief Verifies HTTP/1.0 falls back to Content-Length without trailers.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_http10_trailer_omission(uint16_t port) {
    static const char request[] =
        "GET /api/trailers HTTP/1.0\r\n"
        "Connection: close\r\n"
        "\r\n";
    char response[4096];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    while (received + 1U < sizeof(response)) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "{\"code\":17}") != NULL)
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    if (strstr(response, "HTTP/1.0 200 OK") == NULL ||
        strstr(response, "Content-Length: 11\r\n") == NULL ||
        strstr(response, "Transfer-Encoding:") != NULL ||
        strstr(response, "X-Pkgtool-Checksum:") != NULL ||
        strstr(response, "{\"code\":17}") == NULL) {
        fprintf(stderr, "HTTP/1.0 trailer fallback response:\n%s\n", response);
        return 1;
    }
    return 0;
}

/**
 * @brief Verifies a chunked trailer response can share a keep-alive connection.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_http1_trailer_keep_alive(uint16_t port) {
    static const char first_request[] =
        "GET /api/trailers HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: keep-alive\r\n"
        "\r\n";
    static const char second_request[] =
        "GET /api/ping HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Connection: close\r\n"
        "\r\n";
    static const char expected_trailer[] =
        "b\r\n{\"code\":17}\r\n"
        "0\r\n"
        "X-Pkgtool-Checksum: 1234\r\n"
        "X-Pkgtool-Complete: yes\r\n"
        "\r\n";
    char first_response[4096];
    char second_response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, first_request, sizeof(first_request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(first_request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    while (received + 1U < sizeof(first_response)) {
        ssize_t size = recv(
            socket_handle, first_response + received,
            sizeof(first_response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        first_response[received] = '\0';
        if (strstr(first_response, expected_trailer) != NULL)
            break;
    }
    first_response[received] = '\0';
    if (strstr(first_response, "Connection: keep-alive\r\n") == NULL ||
        strstr(first_response, expected_trailer) == NULL ||
        send(
            socket_handle, second_request, sizeof(second_request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(second_request) - 1U)) {
        (void)close(socket_handle);
        fprintf(
            stderr, "HTTP/1.1 trailer keep-alive first response:\n%s\n",
            first_response);
        return 1;
    }
    received = 0U;
    while (received + 1U < sizeof(second_response)) {
        ssize_t size = recv(
            socket_handle, second_response + received,
            sizeof(second_response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        second_response[received] = '\0';
        if (strstr(
                second_response,
                "{\"code\":200,\"message\":\"pong\"}") != NULL)
            break;
    }
    second_response[received] = '\0';
    (void)close(socket_handle);
    if (strstr(second_response, "HTTP/1.1 200 OK") == NULL ||
        strstr(
            second_response,
            "{\"code\":200,\"message\":\"pong\"}") == NULL) {
        fprintf(
            stderr, "HTTP/1.1 trailer keep-alive second response:\n%s\n",
            second_response);
        return 1;
    }
    return 0;
}

/**
 * @brief Verifies a 302 response with a Location header.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_redirect(uint16_t port) {
    static const char request[] =
        "GET /api/redirect HTTP/1.1\r\nHost: localhost\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "{\"code\":302}") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 302 Found") == NULL ||
           strstr(response, "Location: /api/ping\r\n") == NULL ||
           strstr(response, "{\"code\":302}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies one injected CORS preflight response.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_cors_preflight(uint16_t port) {
    static const char request[] =
        "OPTIONS /api/ping HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Origin: https://example.test\r\n"
        "Access-Control-Request-Method: GET\r\n"
        "Access-Control-Request-Headers: X-Test\r\n"
        "\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "\r\n\r\n") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 204 No Content") == NULL ||
           strstr(
               response,
               "Access-Control-Allow-Origin: https://example.test\r\n") == NULL ||
           strstr(
               response,
               "Access-Control-Allow-Methods: GET, POST\r\n") == NULL ||
           strstr(
               response,
               "Access-Control-Allow-Headers: X-Test\r\n") == NULL ||
           strstr(response, "Access-Control-Max-Age: 600\r\n") == NULL ||
           strstr(
               response,
               "Access-Control-Allow-Credentials: true\r\n") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies CORS headers on one normal routed response.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_cors_get(uint16_t port) {
    static const char request[] =
        "GET /api/ping HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Origin: https://example.test\r\n"
        "\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "{\"code\":200,\"message\":\"pong\"}") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(
               response,
               "Access-Control-Allow-Origin: https://example.test\r\n") == NULL ||
           strstr(response, "Vary: Origin\r\n") == NULL ||
           strstr(
               response,
               "Access-Control-Expose-Headers: X-Pkgtool-Test\r\n") == NULL
        ? 1 : 0;
}

/**
 * @brief Uploads one raw body and verifies a streamed file response.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_file_transfer(uint16_t port) {
    static const char body[] = "framework-file-transfer-payload";
    char request[512];
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int request_length;
    int socket_handle;
    request_length = snprintf(
        request, sizeof(request),
        "POST /api/file-echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/octet-stream\r\n"
        "Content-Length: %zu\r\n"
        "\r\n"
        "%s",
        sizeof(body) - 1U, body);
    if (request_length <= 0 ||
        (size_t)request_length >= sizeof(request))
        return 1;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != request_length) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, body) != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    if (strstr(response, "HTTP/1.1 200") == NULL ||
        strstr(
            response,
            "Content-Type: application/octet-stream") == NULL ||
        strstr(response, body) == NULL)
        fprintf(stderr, "file transfer response: %s\n", response);
    return strstr(response, "HTTP/1.1 200") == NULL ||
           strstr(
               response,
               "Content-Type: application/octet-stream") == NULL ||
           strstr(response, body) == NULL
        ? 1 : 0;
}

/**
 * @brief Uploads one chunked body through the file-field path.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_chunked_upload(uint16_t port) {
    static const char request[] =
        "POST /api/file-echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/octet-stream\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n"
        "8\r\nchunked-\r\n"
        "5\r\nfile-\r\n"
        "7\r\npayload\r\n"
        "0\r\n\r\n";
    static const char expected[] = "chunked-file-payload";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, expected) != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200 OK") == NULL ||
           strstr(response, expected) == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies chunked JSON request decoding and schema binding.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_chunked_json(uint16_t port) {
    static const char request[] =
        "POST /api/echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/json\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n"
        "B\r\n{\"value\":9}\r\n"
        "0\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "{\"code\":9,\"message\":\"post\"}") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200 OK") == NULL ||
           strstr(response, "{\"code\":9,\"message\":\"post\"}") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies one raw request status and forced connection close.
 *
 * @param port Server port.
 * @param request Complete encoded request.
 * @param expected_status Expected HTTP status.
 * @return 0 on success; 1 on failure.
 */
static int request_status_error(
    uint16_t port, const char *request, int expected_status) {
    char response[2048];
    char expected_line[32];
    struct sockaddr_in address;
    size_t response_size = 0U;
    int socket_handle;
    if (request == NULL)
        return 1;
    snprintf(
        expected_line, sizeof(expected_line),
        "HTTP/1.1 %d", expected_status);
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, strlen(request),
            MSG_NOSIGNAL) != (ssize_t)strlen(request) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    (void)close(socket_handle);
    return strstr(response, expected_line) == NULL ||
           strstr(response, "Connection: close\r\n") == NULL
        ? 1 : 0;
}

/**
 * @brief Ensures trailing pipelined bytes force connection closure.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_chunked_trailing_bytes(uint16_t port) {
    static const char request[] =
        "POST /api/echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/json\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n"
        "B\r\n{\"value\":6}\r\n"
        "0\r\n\r\n"
        "GET /api/ping HTTP/1.1\r\nHost: localhost\r\n\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t response_size = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U) ||
        receive_one_response(
            socket_handle, response, sizeof(response),
            &response_size) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    response[response_size] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200 OK") == NULL ||
           strstr(response, "Connection: close\r\n") == NULL ||
           strstr(response, "{\"code\":6,\"message\":\"post\"}") == NULL
        ? 1 : 0;
}

/**
 * @brief Streams a 3 MiB upload through the file-field path and checks echo.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_large_upload(uint16_t port) {
    const size_t upload_size = 3U * 1024U * 1024U;
    char header[512];
    char response_header[1024];
    unsigned char input[32768];
    unsigned char response[32768];
    struct sockaddr_in address;
    size_t sent = 0U;
    size_t header_size;
    size_t response_header_size = 0U;
    size_t body_size = 0U;
    int headers_done = 0;
    int socket_handle;
    header_size = (size_t)snprintf(
        header, sizeof(header),
        "POST /api/file-echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/octet-stream\r\n"
        "Content-Length: %zu\r\n"
        "\r\n",
        upload_size);
    if (header_size >= sizeof(header))
        return 1;
    memset(input, 0x55, sizeof(input));
    input[sizeof(input) - 1U] = 0x5aU;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0) {
        (void)close(socket_handle);
        return 1;
    }
    while (sent < header_size) {
        ssize_t result = send(
            socket_handle, header + sent, header_size - sent,
            MSG_NOSIGNAL);
        if (result <= 0) {
            (void)close(socket_handle);
            return 1;
        }
        sent += (size_t)result;
    }
    sent = 0U;
    while (sent < upload_size) {
        size_t chunk = upload_size - sent;
        ssize_t result;
        if (chunk > sizeof(input))
            chunk = sizeof(input);
        result = send(socket_handle, input, chunk, MSG_NOSIGNAL);
        if (result <= 0) {
            (void)close(socket_handle);
            return 1;
        }
        sent += (size_t)result;
    }
    while (body_size < upload_size) {
        ssize_t received = recv(
            socket_handle, response, sizeof(response), 0);
        size_t index;
        if (received <= 0)
            break;
        for (index = 0U; index < (size_t)received; ++index) {
            unsigned char value = response[index];
            if (!headers_done) {
                if (response_header_size + 1U >= sizeof(response_header)) {
                    (void)close(socket_handle);
                    return 1;
                }
                response_header[response_header_size++] = (char)value;
                if (response_header_size >= 4U &&
                    memcmp(
                        response_header + response_header_size - 4U,
                        "\r\n\r\n", 4U) == 0)
                    headers_done = 1;
            } else {
                if ((body_size == 0U && value != 0x55U) ||
                    (body_size + 1U == upload_size && value != 0x5aU)) {
                    (void)close(socket_handle);
                    return 1;
                }
                ++body_size;
            }
        }
    }
    (void)close(socket_handle);
    response_header[
        response_header_size < sizeof(response_header)
            ? response_header_size : sizeof(response_header) - 1U] = '\0';
    return headers_done && body_size == upload_size &&
            strstr(response_header, "HTTP/1.1 200") != NULL
        ? 0 : 1;
}

/**
 * @brief Verifies the configured upload limit rejects before body transfer.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_upload_over_limit(uint16_t port) {
    static const char request[] =
        "POST /api/file-echo HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: application/octet-stream\r\n"
        "Content-Length: 4194304\r\n"
        "\r\n";
    char response[1024];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "Payload Too Large") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 413") == NULL ||
           strstr(response, "Payload Too Large") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies a response file larger than the JSON response buffer.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_large_file(uint16_t port) {
    static const char request[] =
        "GET /api/file-large HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";
    const size_t expected_size = 10U * 1024U * 1024U;
    struct sockaddr_in address;
    char header[1024];
    unsigned char buffer[32768];
    size_t header_size = 0U;
    size_t body_size = 0U;
    int headers_done = 0;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    while (body_size < expected_size) {
        ssize_t received = recv(
            socket_handle, buffer, sizeof(buffer), 0);
        size_t index;
        if (received <= 0)
            break;
        for (index = 0U; index < (size_t)received; ++index) {
            unsigned char value = buffer[index];
            if (!headers_done) {
                if (header_size + 1U >= sizeof(header)) {
                    (void)close(socket_handle);
                    return 1;
                }
                header[header_size++] = (char)value;
                header[header_size] = '\0';
                if (header_size >= 4U &&
                    memcmp(header + header_size - 4U, "\r\n\r\n", 4U) == 0)
                    headers_done = 1;
            } else {
                if ((body_size == 0U && value != 0x4cU) ||
                    (body_size + 1U == expected_size && value != 0x5aU)) {
                    (void)close(socket_handle);
                    return 1;
                }
                ++body_size;
            }
        }
    }
    (void)close(socket_handle);
    return headers_done && body_size == expected_size &&
            strstr(header, "HTTP/1.1 200") != NULL &&
            strstr(header, "Content-Length: 10485760") != NULL &&
            strstr(header, "Content-Type: application/octet-stream") != NULL
        ? 0 : 1;
}

/**
 * @brief Verifies one satisfiable single byte range.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_file_range(uint16_t port) {
    static const char request[] =
        "GET /api/file-large HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Range: bytes=10-29\r\n"
        "\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    char *body;
    size_t index;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        body = strstr(response, "\r\n\r\n");
        if (body != NULL && received - (size_t)(body + 4 - response) >= 20U)
            break;
        if (received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    body = strstr(response, "\r\n\r\n");
    if (body == NULL) {
        fprintf(stderr, "range missing body separator: %s\n", response);
        return 1;
    }
    body += 4;
    for (index = 0U; index < 20U; ++index) {
        if ((unsigned char)body[index] != 0x4cU) {
            fprintf(
                stderr, "range body byte %zu = %u: %s\n",
                index, (unsigned)body[index], response);
            return 1;
        }
    }
    if (strstr(response, "HTTP/1.1 206 Partial Content") == NULL ||
        strstr(
            response,
            "Content-Range: bytes 10-29/10485760\r\n") == NULL ||
        strstr(response, "Content-Length: 20\r\n") == NULL)
        fprintf(stderr, "range response: %s\n", response);
    return strstr(response, "HTTP/1.1 206 Partial Content") == NULL ||
           strstr(response, "Accept-Ranges: bytes\r\n") == NULL ||
           strstr(
               response,
               "Content-Range: bytes 10-29/10485760\r\n") == NULL ||
           strstr(response, "Content-Length: 20\r\n") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies one unsatisfiable Range response.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_file_range_invalid(uint16_t port) {
    static const char request[] =
        "GET /api/file-large HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Range: bytes=20000000-20000001\r\n"
        "\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "\r\n\r\n") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 416 Requested Range Not Satisfiable")
                   == NULL &&
           strstr(response, "HTTP/1.1 416") == NULL
        ? 1 :
        strstr(response, "Content-Range: bytes */10485760\r\n") == NULL ||
        strstr(response, "Content-Length: 0\r\n") == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies If-None-Match and 304 response for one file route.
 *
 * @param port Server port.
 * @return 0 on success; 1 on failure.
 */
static int request_file_not_modified(uint16_t port) {
    static const char request[] =
        "GET /api/file-etag HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "If-None-Match: W/\"v1\"\r\n"
        "Range: bytes=0-2\r\n"
        "\r\n";
    char response[2048];
    struct sockaddr_in address;
    size_t received = 0U;
    int socket_handle;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, sizeof(request) - 1U,
            MSG_NOSIGNAL) != (ssize_t)(sizeof(request) - 1U)) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, "\r\n\r\n") != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 304 Not Modified") == NULL ||
           strstr(response, "ETag: \"v1\"\r\n") == NULL ||
           strstr(
               response,
               "Content-Disposition: attachment; filename=\"etag.txt\"\r\n")
                   == NULL ||
           strstr(response, "Content-Length: 0\r\n") == NULL ||
           strstr(response, "Content-Range:") != NULL
        ? 1 : 0;
}

/**
 * @brief Requests one small GET file response and checks its body.
 *
 * @param port Server port.
 * @param path Exact request path.
 * @param expected Expected body.
 * @return 0 on success; 1 on failure.
 */
static int request_small_file(
    uint16_t port, const char *path, const char *expected) {
    char request[512];
    char response[1024];
    struct sockaddr_in address;
    size_t received = 0U;
    int request_length;
    int socket_handle;
    request_length = snprintf(
        request, sizeof(request),
        "GET %s HTTP/1.1\r\nHost: localhost\r\n\r\n", path);
    if (request_length <= 0 ||
        (size_t)request_length >= sizeof(request))
        return 1;
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != request_length) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, expected) != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, "HTTP/1.1 200") == NULL ||
           strstr(response, "Content-Type: application/octet-stream") == NULL ||
           strstr(response, expected) == NULL
        ? 1 : 0;
}

/**
 * @brief Verifies one handler-selected business HTTP status.
 */
static int request_business_status(uint16_t port, int expected_status) {
    struct sockaddr_in address;
    char request[256];
    char response[2048];
    char expected_line[32];
    char expected_body[64];
    size_t received = 0U;
    int request_length;
    int socket_handle;
    request_length = snprintf(
        request, sizeof(request),
        "GET /api/business-status?status=%d HTTP/1.1\r\n"
        "Host: localhost\r\n\r\n",
        expected_status);
    if (request_length <= 0 || (size_t)request_length >= sizeof(request))
        return 1;
    snprintf(
        expected_line, sizeof(expected_line),
        "HTTP/1.1 %d", expected_status);
    snprintf(
        expected_body, sizeof(expected_body),
        "{\"code\":%d,\"message\":\"error\"}", expected_status);
    memset(&address, 0, sizeof(address));
    socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0)
        return 1;
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(0x7f000001U);
    if (connect(
            socket_handle, (const struct sockaddr *)&address,
            sizeof(address)) != 0 ||
        send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != request_length) {
        (void)close(socket_handle);
        return 1;
    }
    for (;;) {
        ssize_t size = recv(
            socket_handle, response + received,
            sizeof(response) - 1U - received, 0);
        if (size <= 0)
            break;
        received += (size_t)size;
        response[received] = '\0';
        if (strstr(response, expected_body) != NULL ||
            received + 1U >= sizeof(response))
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, expected_line) == NULL ||
           strstr(response, expected_body) == NULL
        ? 1 : 0;
}

/**
 * @brief Runs the high-level HTTP application test.
 *
 * @return Returns 0 on success; 1 on failure.
 */
int main(void) {
    static const struct pkgtool_http_field_rule no_requests[] = {{0}};
    static const struct pkgtool_http_field_rule responses[] = {
        {"code", "long long", NULL,
         offsetof(struct ping_response, code), 0, 0},
        {"message", "char[]", NULL,
         offsetof(struct ping_response, message), 32, 0},
        {0}
    };
    static const struct pkgtool_http_field_rule post_requests[] = {
        {"value", "long long", "AUTO", 0, 0,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    static const struct pkgtool_http_field_rule business_requests[] = {
        {"status", "int", "GET", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    static const struct pkgtool_http_field_rule path_requests[] = {
        {"user", "char[]", "PATH", 0, 0,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {"value", "long long", "PATH", 0, 0,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    static const struct pkgtool_http_field_rule file_requests[] = {
        {"file", "http_file", "BODY", 0, 0,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    static const struct pkgtool_http_field_rule file_responses[] = {
        {"file", "http_file", NULL,
         offsetof(struct file_response, file), 0, 0},
        {0}
    };
    static const struct pkgtool_http_field_rule cookie_requests[] = {
        {"cookies", "cookie", "COOKIE", 0, 0,
         PKGTOOL_HTTP_FIELD_REQUIRED},
        {0}
    };
    static const struct pkgtool_http_field_rule cookie_responses[] = {
        {"cookies", "cookie", NULL,
         offsetof(struct cookie_response, cookie), 0, 0},
        {0}
    };
    static const struct pkgtool_http_field_rule header_responses[] = {
        {"code", "long long", NULL,
         offsetof(struct header_response, code), 0, 0},
        {"headers", "http_header", NULL,
         offsetof(struct header_response, headers), 0, 0},
        {0}
    };
    static const struct pkgtool_http_field_rule trailer_responses[] = {
        {"code", "long long", NULL,
         offsetof(struct trailer_response, code), 0, 0},
        {"trailers", "http_trailer", NULL,
         offsetof(struct trailer_response, trailers), 0, 0},
        {0}
    };
    static const struct pkgtool_http_field_rule etag_responses[] = {
        {"file", "http_file", NULL,
         offsetof(struct file_etag_response, file), 0, 0},
        {"headers", "http_header", NULL,
         offsetof(struct file_etag_response, headers), 0, 0},
        {0}
    };
    static const struct pkgtool_http_field_rule file_trailer_responses[] = {
        {"file", "http_file", NULL,
         offsetof(struct file_trailer_response, file), 0, 0},
        {"trailers", "http_trailer", NULL,
         offsetof(struct file_trailer_response, trailers), 0, 0},
        {0}
    };
    struct pkgtool_http_registration registration;
    struct pkgtool_http_registration post_registration;
    struct pkgtool_http_registration business_registration;
    struct pkgtool_http_registration path_registration;
    struct pkgtool_http_registration file_registration;
    struct pkgtool_http_registration large_file_registration;
    struct pkgtool_http_registration retain_file_registration;
    struct pkgtool_http_registration reuse_file_registration;
    struct pkgtool_http_registration cookie_registration;
    struct pkgtool_http_registration header_registration;
    struct pkgtool_http_registration trailer_registration;
    struct pkgtool_http_registration redirect_registration;
    struct pkgtool_http_registration etag_registration;
    struct pkgtool_http_registration file_trailer_registration;
    struct http_server server_storage;
    struct http_server *server = &server_storage;
    struct http_cors cors;
    uint16_t port = 0U;
    int result = 0;
    int stage = 0;
    int server_initialized = 0;
    int cors_initialized = 0;
    if (test_path_parameter_match() != 0) {
        fprintf(stderr, "path parameter matcher failed\n");
        return 1;
    }
    stage = 1;
    if (http_server_init(server, "application-smoke") != 0) {
        result = 1;
        goto cleanup;
    }
    server_initialized = 1;
    test_server = server;
    if (http_server_get_lifecycle_state(server) !=
        HTTP_SERVER_STATE_STOPPED) {
        result = 1;
        goto cleanup;
    }
    stage = 2;
    if (http_cors_init(&cors) != 0) {
        result = 1;
        goto cleanup;
    }
    cors_initialized = 1;
    if (http_server_set_log_callback(
            server, test_log_callback, NULL) != 0 ||
        http_server_set_bind_address(server, "127.0.0.1") != 0 ||
        http_server_set_port(server, 0U) != 0 ||
        http_server_set_file_block_size(server, 8192U) != 0 ||
        http_server_set_file_memory_cache_size(server, 64U * 1024U) != 0 ||
        http_server_set_file_cache_size(server, 16U * 1024U * 1024U) != 0 ||
        http_server_set_file_table_levels(server, 2U) != 0 ||
        http_server_set_file_upload_limit(
            server, 3U * 1024U * 1024U) != 0 ||
        http_server_set_keep_alive_enabled(server, 1) != 0 ||
        http_server_set_keep_alive_timeout_ms(server, 1000U) != 0 ||
        http_server_set_max_requests_per_connection(server, 10U) != 0 ||
        http_server_get_file_memory_cache_size(server) != 64U * 1024U ||
        http_server_get_file_cache_size(server) != 16U * 1024U * 1024U ||
        http_server_get_file_block_size(server) != 8192U ||
        http_server_get_file_table_levels(server) != 2U ||
        http_server_get_file_upload_limit(server) !=
            3U * 1024U * 1024U ||
        http_server_get_keep_alive_enabled(server) != 1 ||
        http_server_get_keep_alive_timeout_ms(server) != 1000U ||
        http_server_get_max_requests_per_connection(server) != 10U ||
        http_cors_set_enabled(&cors, 1) != 0 ||
        http_cors_set_allow_origin(
            &cors, "https://example.test") != 0 ||
        http_cors_set_allow_methods(&cors, "GET, POST") != 0 ||
        http_cors_set_allow_headers(&cors, "X-Test") != 0 ||
        http_cors_set_expose_headers(
            &cors, "X-Pkgtool-Test") != 0 ||
        http_cors_set_max_age(&cors, 600U) != 0 ||
        http_cors_set_allow_credentials(&cors, 1) != 0 ||
        http_server_set_cors_policy(
            server, http_cors_callback, &cors) != 0) {
        result = 1;
        goto cleanup;
    }
    stage = 3;
    if (pkgtool_http_registration_init(
            &registration, "GET", "/api/ping", no_requests,
            responses, sizeof(struct ping_response), ping_handler,
            ping_end) != 0) {
        result = 1;
        goto cleanup;
    }
    stage = 4;
    if (http_server_register(server, &registration) != 0) {
        result = 1;
        goto cleanup;
    }
    stage = 4;
    if (pkgtool_http_registration_init(
            &post_registration, "POST", "/api/echo", post_requests,
            responses, sizeof(struct ping_response), echo_handler,
            echo_end) != 0 ||
        http_server_register(server, &post_registration) != 0 ||
        pkgtool_http_registration_init(
            &business_registration, "GET", "/api/business-status",
            business_requests, responses, sizeof(struct ping_response),
            business_status_handler, business_status_end) != 0 ||
        http_server_register(server, &business_registration) != 0 ||
        pkgtool_http_registration_init(
            &path_registration, "GET", "/api/path/{user}/{value}",
            path_requests, responses, sizeof(struct ping_response),
            path_parameter_handler, path_parameter_end) != 0 ||
        http_server_register(server, &path_registration) != 0 ||
        pkgtool_http_registration_init(
            &file_registration, "POST", "/api/file-echo",
            file_requests, file_responses, sizeof(struct file_response),
            file_echo_handler, file_echo_end) != 0 ||
        http_server_register(server, &file_registration) != 0 ||
        pkgtool_http_registration_init(
            &large_file_registration, "GET", "/api/file-large",
            no_requests, file_responses, sizeof(struct file_response),
            large_file_handler, file_echo_end) != 0 ||
        http_server_register(server, &large_file_registration) != 0 ||
        pkgtool_http_registration_init(
            &retain_file_registration, "GET", "/api/file-retain",
            no_requests, file_responses, sizeof(struct file_response),
            file_retain_handler, file_retain_end) != 0 ||
        http_server_register(server, &retain_file_registration) != 0 ||
        pkgtool_http_registration_init(
            &reuse_file_registration, "GET", "/api/file-reuse",
            no_requests, file_responses, sizeof(struct file_response),
            file_reuse_handler, file_reuse_end) != 0 ||
        http_server_register(server, &reuse_file_registration) != 0 ||
        pkgtool_http_registration_init(
            &cookie_registration, "GET", "/api/cookie",
            cookie_requests, cookie_responses,
            sizeof(struct cookie_response), cookie_handler,
            cookie_end) != 0 ||
        http_server_register(server, &cookie_registration) != 0 ||
        pkgtool_http_registration_init(
            &header_registration, "GET", "/api/headers",
            no_requests, header_responses,
            sizeof(struct header_response), header_handler,
            header_end) != 0 ||
        http_server_register(server, &header_registration) != 0 ||
        pkgtool_http_registration_init(
            &trailer_registration, "GET", "/api/trailers",
            no_requests, trailer_responses,
            sizeof(struct trailer_response), trailer_handler,
            trailer_end) != 0 ||
        http_server_register(server, &trailer_registration) != 0 ||
        pkgtool_http_registration_init(
            &redirect_registration, "GET", "/api/redirect",
            no_requests, header_responses,
            sizeof(struct header_response), redirect_handler,
            header_end) != 0 ||
        http_server_register(server, &redirect_registration) != 0 ||
        pkgtool_http_registration_init(
            &etag_registration, "GET", "/api/file-etag",
            no_requests, etag_responses,
            sizeof(struct file_etag_response), file_etag_handler,
            file_etag_end) != 0 ||
        http_server_register(server, &etag_registration) != 0 ||
        pkgtool_http_registration_init(
            &file_trailer_registration, "GET", "/api/file-trailers",
            no_requests, file_trailer_responses,
            sizeof(struct file_trailer_response), file_trailer_handler,
            file_trailer_end) != 0 ||
        http_server_register(server, &file_trailer_registration) != 0) {
        result = 1;
        goto cleanup;
    }
    stage = 5;
    if (http_server_start(server, &port) != 0 ||
        port == 0U ||
        http_server_get_lifecycle_state(server) !=
            HTTP_SERVER_STATE_RUNNING ||
        pkgtool_network_debug_leased_worker_count() != 0U) {
        result = 1;
        goto cleanup;
    }
    stage = 6;
    if (request_ping(port) != 0) {
        fprintf(stderr, "GET ping request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_keep_alive_sequence(port) != 0) {
        fprintf(stderr, "keep-alive sequence failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_http10_keep_alive(port) != 0) {
        fprintf(stderr, "HTTP/1.0 keep-alive failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_concurrent_ping(port) != 0) {
        fprintf(stderr, "concurrent ping requests failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_cors_preflight(port) != 0) {
        fprintf(stderr, "CORS preflight failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_cors_get(port) != 0) {
        fprintf(stderr, "CORS response headers failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_cookie(port) != 0) {
        fprintf(stderr, "cookie request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_headers(port) != 0) {
        fprintf(stderr, "custom response headers failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_http1_trailers(
            port, "/api/trailers",
            "b\r\n{\"code\":17}\r\n"
            "0\r\n"
            "X-Pkgtool-Checksum: 1234\r\n"
            "X-Pkgtool-Complete: yes\r\n"
            "\r\n") != 0) {
        fprintf(stderr, "HTTP/1.1 response trailers failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_http1_trailers(
            port, "/api/file-trailers",
            "11\r\nfile-trailer-body\r\n"
            "0\r\n"
            "X-Pkgtool-Checksum: file-1234\r\n"
            "\r\n") != 0) {
        fprintf(stderr, "HTTP/1.1 file response trailers failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_http10_trailer_omission(port) != 0) {
        fprintf(stderr, "HTTP/1.0 trailer omission failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_http1_trailer_keep_alive(port) != 0) {
        fprintf(stderr, "HTTP/1.1 trailer keep-alive failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_redirect(port) != 0) {
        fprintf(stderr, "redirect response failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_post(port) != 0) {
        fprintf(stderr, "POST echo request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_expect_continue(port) != 0) {
        fprintf(stderr, "Expect 100-continue request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_expect_unsupported(port) != 0) {
        fprintf(stderr, "unsupported Expect request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_status_error(
            port,
            "POST /api/echo HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Content-Length: 0\r\n"
            "Expect: 100-continue\r\n"
            "Expect: 100-continue\r\n"
            "\r\n",
            417) != 0) {
        fprintf(stderr, "duplicate Expect rejection failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_path_parameters(port) != 0) {
        fprintf(stderr, "path parameter request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_file_transfer(port) != 0) {
        fprintf(stderr, "file transfer request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_chunked_upload(port) != 0) {
        fprintf(stderr, "chunked upload request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_chunked_json(port) != 0) {
        fprintf(stderr, "chunked JSON request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_status_error(
            port,
            "POST /api/echo HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Transfer-Encoding: chunked\r\n"
            "\r\n"
            "Z\r\n",
            400) != 0) {
        fprintf(stderr, "malformed chunked request status failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_chunked_trailing_bytes(port) != 0) {
        fprintf(stderr, "chunked trailing-byte closure failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_status_error(
            port,
            "POST /api/echo HTTP/1.1\r\n"
            "Host: localhost\r\n"
            "Transfer-Encoding: chunked\r\n"
            "\r\n"
            "200001\r\n",
            413) != 0) {
        fprintf(stderr, "oversized chunked request status failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_status_error(
            port,
            "GET /api/ping HTTP/1.1\r\n"
            "\r\n",
            400) != 0) {
        fprintf(stderr, "missing HTTP/1.1 Host rejection failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_large_upload(port) != 0) {
        fprintf(stderr, "large upload request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_upload_over_limit(port) != 0) {
        fprintf(stderr, "upload limit rejection failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_large_file(port) != 0) {
        fprintf(stderr, "large file transfer request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_file_range(port) != 0) {
        fprintf(stderr, "file range request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_file_range_invalid(port) != 0) {
        fprintf(stderr, "invalid file range request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_file_not_modified(port) != 0) {
        fprintf(stderr, "file not-modified request failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_small_file(
            port, "/api/file-retain", "retained-file") != 0) {
        fprintf(stderr, "retained file response failed\n");
        result = 1;
        goto cleanup;
    }
    {
        int attempt;
        for (attempt = 0; attempt < 100; ++attempt) {
            if (atomic_load(&retain_end_calls) == 1 &&
                http_server_get_file_count(server) == 1U)
                break;
            {
                struct timespec delay = {0, 1000000L};
                (void)nanosleep(&delay, NULL);
            }
        }
        if (atomic_load(&retain_end_calls) != 1 ||
            http_server_get_file_count(server) != 1U)
            result = 1;
    }
    if (result != 0) {
        fprintf(stderr, "framework released user-owned file\n");
        goto cleanup;
    }
    if (request_small_file(
            port, "/api/file-reuse", "retained-file") != 0) {
        fprintf(stderr, "retained file reuse failed\n");
        result = 1;
        goto cleanup;
    }
    if (request_business_status(port, 401) != 0 ||
        request_business_status(port, 403) != 0 ||
        request_business_status(port, 404) != 0) {
        fprintf(stderr, "business status request failed\n");
        result = 1;
        goto cleanup;
    }
    if (atomic_load(&end_calls) != 103 ||
        atomic_load(&post_end_calls) != 4 ||
        atomic_load(&business_end_calls) != 3 ||
        atomic_load(&cookie_end_calls) != 1 ||
        atomic_load(&header_end_calls) != 2 ||
        atomic_load(&trailer_end_calls) != 3 ||
        atomic_load(&file_trailer_end_calls) != 1 ||
        atomic_load(&log_calls) != 134 ||
        atomic_load(&path_end_calls) != 1 ||
        atomic_load(&etag_end_calls) != 1 ||
        atomic_load(&log_id_errors) != 0) {
        fprintf(
            stderr,
            "JSON end counts mismatch: end=%d post=%d business=%d "
            "cookie=%d header=%d trailer=%d file_trailer=%d log=%d/%d "
            "path=%d etag=%d ids=%d\n",
            atomic_load(&end_calls), atomic_load(&post_end_calls),
            atomic_load(&business_end_calls),
            atomic_load(&cookie_end_calls), atomic_load(&header_end_calls),
            atomic_load(&trailer_end_calls),
            atomic_load(&file_trailer_end_calls),
            atomic_load(&log_calls), 134,
            atomic_load(&path_end_calls), atomic_load(&etag_end_calls),
            atomic_load(&log_id_errors));
        result = 1;
        goto cleanup;
    }
    {
        int attempt;
        for (attempt = 0; attempt < 100; ++attempt) {
            if (atomic_load(&file_end_calls) == 6 &&
                atomic_load(&retain_end_calls) == 2 &&
                http_server_get_file_count(server) == 0U)
                break;
            {
                struct timespec delay = {0, 1000000L};
                (void)nanosleep(&delay, NULL);
            }
        }
        if (atomic_load(&file_end_calls) != 6 ||
            atomic_load(&retain_end_calls) != 2 ||
            http_server_get_file_count(server) != 0U) {
            result = 1;
            goto cleanup;
        }
    }
    stage = 7;
    {
        int attempt;
        if (request_verify_idle_timeout(port) != 0) {
            fprintf(stderr, "reactor keep-alive timeout failed\n");
            result = 1;
            goto cleanup;
        }
        for (attempt = 0; attempt < 100; ++attempt) {
            if (http_server_get_exchange_count(server) == 0U)
                break;
            {
                struct timespec delay = {0, 1000000L};
                (void)nanosleep(&delay, NULL);
            }
        }
        if (http_server_get_exchange_count(server) != 0U) {
            fprintf(stderr, "timed-out exchange was not released\n");
            result = 1;
            goto cleanup;
        }
        int idle_connection = request_open_idle_keep_alive(port);
        if (idle_connection < 0 ||
            http_server_get_session_count(server) != 1U ||
            http_server_get_exchange_count(server) != 1U) {
            if (idle_connection >= 0)
                (void)close(idle_connection);
            fprintf(stderr, "failed to establish idle keep-alive exchange\n");
            result = 1;
            goto cleanup;
        }
        if (http_server_stop_force(server) != 0 ||
            http_server_get_session_count(server) != 0U ||
            http_server_get_exchange_count(server) != 0U ||
            http_server_get_started(server) != 0 ||
            http_server_get_lifecycle_state(server) !=
                HTTP_SERVER_STATE_STOPPED) {
            (void)close(idle_connection);
            fprintf(stderr, "forced server shutdown failed\n");
            result = 1;
            goto cleanup;
        }
        (void)close(idle_connection);
        result = 0;
        if (http_server_start(server, &port) != 0 ||
            port == 0U ||
            http_server_get_lifecycle_state(server) !=
                HTTP_SERVER_STATE_RUNNING ||
            http_server_stop(server) != 0 ||
            http_server_get_lifecycle_state(server) !=
                HTTP_SERVER_STATE_STOPPED) {
            fprintf(stderr, "server restart after forced shutdown failed\n");
            result = 1;
        }
    }
cleanup:
    if (result != 0)
        fprintf(stderr, "http application smoke failed at stage %d\n", stage);
    if (server_initialized && http_server_release(server) != 0 && result == 0)
        result = 1;
    if (cors_initialized && http_cors_release(&cors) != 0 && result == 0)
        result = 1;
    return result;
}
