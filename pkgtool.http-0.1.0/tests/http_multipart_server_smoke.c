/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http_multipart_server_smoke.c
 * @brief Verifies multipart/form-data through the real HTTP/1 server path.
 */
#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "http_server.h"

struct multipart_response {
    char title[32];
    char filename[64];
};

struct code_response {
    int64_t code;
};

static const struct pkgtool_http_field_rule multipart_response_fields[] = {
    {"title", "char[]", NULL,
     offsetof(struct multipart_response, title),
     sizeof(((struct multipart_response *)0)->title), 0U},
    {"filename", "char[]", NULL,
     offsetof(struct multipart_response, filename),
     sizeof(((struct multipart_response *)0)->filename), 0U},
    {0}
};

static const struct pkgtool_http_field_rule multipart_request_fields[] = {
    {"title", "char*", "MULTIPART", 0U, 0U,
     PKGTOOL_HTTP_FIELD_REQUIRED},
    {"upload", "http_part", "MULTIPART", 0U, 0U,
     PKGTOOL_HTTP_FIELD_REQUIRED},
    {0}
};

static const struct pkgtool_http_field_rule code_response_fields[] = {
    {"code", "long long", NULL,
     offsetof(struct code_response, code), 0U, 0U},
    {0}
};

/** @brief Makes one code response. */
static void *code_response_make(int64_t code, int *response_count) {
    struct code_response *response;
    if (response_count == NULL)
        return NULL;
    response = (struct code_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    response->code = code;
    *response_count = 1;
    return response;
}

static void *pattern_wildcard_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return code_response_make(11, response_count);
}

static void *pattern_template_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return code_response_make(12, response_count);
}

static void *pattern_regex_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return code_response_make(13, response_count);
}

static void *pattern_exact_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    return code_response_make(14, response_count);
}

static int code_response_end(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Returns multipart metadata from bound request arguments.
 */
static void *multipart_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    const char *title;
    struct http_part *part;
    struct multipart_response *response;
    (void)status;
    if (argc != 2 || response_count == NULL)
        return NULL;
    title = (const char *)(uintptr_t)argv[0].data;
    part = (struct http_part *)(uintptr_t)argv[1].data;
    if (title == NULL || part == NULL)
        return NULL;
    response = (struct multipart_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    (void)snprintf(response->title, sizeof(response->title), "%s", title);
    (void)snprintf(
        response->filename, sizeof(response->filename), "%s",
        http_part_get_filename(part));
    *response_count = 1;
    return response;
}

/** @brief Releases one multipart response. */
static int multipart_end(void *response) {
    free(response);
    return 0;
}

/** @brief Opens one loopback connection. */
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

/** @brief Sends one multipart request and verifies its JSON response. */
static int request_multipart(uint16_t port) {
    static const char body[] =
        "--BoundaryXYZ\r\n"
        "Content-Disposition: form-data; name=\"title\"\r\n"
        "\r\n"
        "hello\r\n"
        "--BoundaryXYZ\r\n"
        "Content-Disposition: form-data; name=\"upload\"; "
        "filename=\"sample.txt\"\r\n"
        "Content-Type: text/plain\r\n"
        "\r\n"
        "file-content\r\n"
        "--BoundaryXYZ--\r\n";
    char request[2048];
    char response[4096];
    size_t received = 0U;
    int request_length;
    int socket_handle;
    request_length = snprintf(
        request, sizeof(request),
        "POST /upload HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: multipart/form-data; boundary=BoundaryXYZ\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n%s",
        sizeof(body) - 1U, body);
    if (request_length <= 0 ||
        (size_t)request_length >= sizeof(request))
        return 1;
    socket_handle = connect_loopback(port);
    if (socket_handle < 0)
        return 1;
    if (send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != (ssize_t)request_length) {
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
        if (strstr(response, "{\"title\":\"hello\",\"filename\":\"sample.txt\"}") != NULL)
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(
               response,
               "{\"title\":\"hello\",\"filename\":\"sample.txt\"}") != NULL
        ? 0 : 1;
}

/** @brief Sends one GET and checks exact JSON code. */
static int request_code(
    uint16_t port, const char *path, const char *expected_body) {
    char request[512];
    char response[2048];
    size_t received = 0U;
    int request_length;
    int socket_handle;
    request_length = snprintf(
        request, sizeof(request),
        "GET %s HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n",
        path);
    if (request_length <= 0 ||
        (size_t)request_length >= sizeof(request))
        return 1;
    socket_handle = connect_loopback(port);
    if (socket_handle < 0)
        return 1;
    if (send(
            socket_handle, request, (size_t)request_length,
            MSG_NOSIGNAL) != (ssize_t)request_length) {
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
        if (strstr(response, expected_body) != NULL)
            break;
    }
    response[received] = '\0';
    (void)close(socket_handle);
    return strstr(response, expected_body) == NULL ? 1 : 0;
}

int main(void) {
    struct http_server server;
    struct pkgtool_http_registration registration;
    struct pkgtool_http_registration wildcard_registration;
    struct pkgtool_http_registration template_registration;
    struct pkgtool_http_registration regex_registration;
    struct pkgtool_http_registration exact_registration;
    uint16_t port = 0U;
    int result = 1;
    if (http_server_init(&server, "multipart-server-smoke") != 0)
        return 1;
    if (http_server_set_bind_address(&server, "127.0.0.1") != 0 ||
        http_server_set_port(&server, 0U) != 0 ||
        pkgtool_http_registration_init(
            &registration, "POST", "/upload", multipart_request_fields,
            multipart_response_fields, sizeof(struct multipart_response),
            multipart_handler, multipart_end) != 0 ||
        pkgtool_http_registration_init(
            &wildcard_registration, "GET", "/features/static/*", NULL,
            code_response_fields, sizeof(struct code_response),
            pattern_wildcard_handler, code_response_end) != 0 ||
        pkgtool_http_registration_init(
            &template_registration, "GET", "/features/user/{id}", NULL,
            code_response_fields, sizeof(struct code_response),
            pattern_template_handler, code_response_end) != 0 ||
        pkgtool_http_registration_init(
            &regex_registration, "GET", "^/features/item/([0-9]+)$",
            NULL, code_response_fields, sizeof(struct code_response),
            pattern_regex_handler, code_response_end) != 0 ||
        pkgtool_http_registration_set_path_mode(
            &regex_registration, PKGTOOL_HTTP_PATH_REGEX) != 0 ||
        pkgtool_http_registration_init(
            &exact_registration, "GET", "/features/item/42", NULL,
            code_response_fields, sizeof(struct code_response),
            pattern_exact_handler, code_response_end) != 0 ||
        http_server_register(&server, &registration) != 0 ||
        http_server_register(&server, &wildcard_registration) != 0 ||
        http_server_register(&server, &template_registration) != 0 ||
        http_server_register(&server, &regex_registration) != 0 ||
        http_server_register(&server, &exact_registration) != 0 ||
        http_server_start(&server, &port) != 0 ||
        port == 0U ||
        request_multipart(port) != 0 ||
        request_code(
            port, "/features/static/logo.png", "{\"code\":11}") != 0 ||
        request_code(
            port, "/features/user/42", "{\"code\":12}") != 0 ||
        request_code(
            port, "/features/item/99", "{\"code\":13}") != 0 ||
        request_code(
            port, "/features/item/42", "{\"code\":14}") != 0)
        goto cleanup;
    result = 0;

cleanup:
    if (http_server_get_started(&server))
        (void)http_server_stop_force(&server);
    (void)http_server_release(&server);
    return result;
}
