/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file http2_structured_request_smoke.c
 * @brief Verifies decoded HTTP/2 fields feed the shared request binder without HTTP/1 text.
 * @note This test isolates the non-text request adapter used by the future h2 provider.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pkgtool_http_message_request.h"

/**
 * @brief Fails one structured-request assertion.
 *
 * @param message Failure label.
 * @param line Source line.
 * @return Always returns 1.
 */
static int fail(const char *message, int line) {
    fprintf(stderr, "http2_structured_request_smoke:%d: %s\n",
            line, message);
    return 1;
}

/**
 * @brief Runs JSON body, query, path and header binding checks.
 *
 * @return 0 on success; 1 on failure.
 */
int main(void) {
    static const char body[] = "{\"username\":\"alice\",\"age\":37}";
    struct pkgtool_http_message_request request;
    char username[32];
    char header[32];
    const char *path;
    const char *query;
    int64_t *age_value;
    size_t length = 0U;
    int64_t age = 0;
    if (pkgtool_http_message_request_init_structured(
            &request, "POST", "/api/users/login?tenant=main",
            body, sizeof(body) - 1U) != 0)
        return fail("structured init", __LINE__);
    if (pkgtool_http_message_request_append_header(
            &request, "content-type", 12U,
            "application/json", 16U) != 0)
        return fail("content type", __LINE__);
    if (pkgtool_http_message_request_append_header(
            &request, "x-client", 8U, "h2-test", 7U) != 0 ||
        pkgtool_http_message_request_state(&request) !=
            PKGTOOL_HTTP_MESSAGE_COMPLETE)
        return fail("structured envelope", __LINE__);
    path = pkgtool_http_message_request_path(&request);
    query = pkgtool_http_message_request_query(&request);
    if (path == NULL || query == NULL ||
        strcmp(path, "/api/users/login") != 0 ||
        strcmp(query, "tenant=main") != 0)
        return fail("structured target", __LINE__);
    if (pkgtool_http_message_request_string_length(
            &request, "JSON", "username", &length) != 0 ||
        length != 5U ||
        pkgtool_http_message_request_string_copy(
            &request, "JSON", "username",
            username, sizeof(username)) != 0 ||
        strcmp(username, "alice") != 0 ||
        (age_value = pkgtool_http_message_request_get(
             &request, "JSON", "age", "int64")) == NULL)
        return fail("body binding", __LINE__);
    age = *age_value;
    if (age != 37)
        return fail("body scalar", __LINE__);
    length = sizeof(header);
    if (pkgtool_http_message_request_string_copy(
            &request, "HEADER", "x-client",
            header, sizeof(header)) != 0 ||
        strcmp(header, "h2-test") != 0 ||
        pkgtool_http_message_request_string_length(
            &request, "QUERY", "tenant", &length) != 0 ||
        length != 4U)
        return fail("header/query binding", __LINE__);
    if (pkgtool_http_message_request_release(&request) != 0)
        return fail("release", __LINE__);
    return 0;
}
