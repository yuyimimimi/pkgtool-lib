/* Copyright (c) 2026 yuyimi. All rights reserved. Proprietary project of yuyimi — not open source. */
/**
 * @file pkgtool_http_message_smoke.c
 * @brief Verifies opaque request/response parsing and automatic field binding.
 * @note Merged-package test for URL/form/JSON decoding, binding and boundaries.
 */
#include <stdint.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "http_server.h"
#include "pkgtool_http_message_request.h"
#include "pkgtool_http_message_response.h"

struct route_result {
    _Alignas(8) long long code;
    _Alignas(8) int scores[2];
    _Alignas(8) char message[64];
    _Alignas(8) char *detail;
};

static int route_handler_calls;
static int route_end_calls;
static int route_array_end_calls;
static int type_route_end_calls;
static int empty_route_end_calls;
static int business_status_end_calls;
static int compact_response_end_calls;
static int empty_schema_end_calls;
static void *route_last_response;
static int array_login_ok;

struct type_result {
    _Alignas(8) char letter;
    _Alignas(8) int signed_int;
    _Alignas(8) unsigned int unsigned_int;
    _Alignas(8) long long wide;
    _Alignas(8) float single;
    _Alignas(8) double number;
    _Alignas(8) bool enabled;
    _Alignas(8) int values[3];
    _Alignas(8) double ratios[2];
    _Alignas(8) char text[16];
    _Alignas(8) char *pointer;
};

struct compact_response {
    char prefix[4];
    int code;
    char suffix[4];
    unsigned char ratio_storage[sizeof(double)];
};

_Static_assert(
    sizeof(struct compact_response) % 8U != 0U,
    "compact response size must not be a multiple of 8");
_Static_assert(
    offsetof(struct compact_response, code) % 8U != 0U,
    "compact response field offset must not be a multiple of 8");
_Static_assert(
    offsetof(struct compact_response, ratio_storage) % 8U != 0U,
    "compact response scalar storage must be unaligned for 8-byte offsets");

static const struct pkgtool_http_field_rule route_requests[] = {
    {"id", "long long", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"name", "char*", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"scores", "int[]", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"ratio", "double", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_OPTIONAL},
    {"note", "char*", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_OPTIONAL},
    {"optional_scores", "int[]", "AUTO", 0, 0,
     PKGTOOL_HTTP_FIELD_OPTIONAL},
    {0}
};

static const struct pkgtool_http_field_rule route_responses[] = {
    {"code", "long long", NULL, offsetof(struct route_result, code), 0, 0},
    {"scores", "int[]", NULL, offsetof(struct route_result, scores), 2, 0},
    {"message", "char[]", NULL, offsetof(struct route_result, message), 64, 0},
    {"detail", "char*", NULL, offsetof(struct route_result, detail), 64, 0},
    {0}
};

static const struct pkgtool_http_field_rule no_requests[] = {{0}};
static const struct pkgtool_http_field_rule list_responses[] = {
    {"code", "long long", NULL, offsetof(struct route_result, code), 0, 0},
    {0}
};
static const struct pkgtool_http_field_rule request_trailers[] = {
    {"trailers", "http_trailer", "HEADER", 0, 0,
     PKGTOOL_HTTP_FIELD_OPTIONAL},
    {0}
};

static const struct pkgtool_http_field_rule business_status_requests[] = {
    {"status", "int", "GET", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {0}
};

static const struct pkgtool_http_field_rule array_login_requests[] = {
    {"name", "char*", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"password", "char*", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {0}
};

static const struct pkgtool_http_field_rule type_requests[] = {
    {"letter", "char", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"signed_int", "int", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"unsigned_int", "unsigned int", "AUTO", 0, 0,
     PKGTOOL_HTTP_FIELD_REQUIRED},
    {"wide", "long long", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"single", "float", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"number", "double", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"enabled", "bool", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"values", "int[]", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"ratios", "double[]", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {"text", "char[]", "AUTO", 0, 0, PKGTOOL_HTTP_FIELD_REQUIRED},
    {0}
};

static const struct pkgtool_http_field_rule type_responses[] = {
    {"letter", "char", NULL, offsetof(struct type_result, letter), 0, 0},
    {"signed_int", "int", NULL,
     offsetof(struct type_result, signed_int), 0, 0},
    {"unsigned_int", "unsigned int", NULL,
     offsetof(struct type_result, unsigned_int), 0, 0},
    {"wide", "long long", NULL, offsetof(struct type_result, wide), 0, 0},
    {"single", "float", NULL, offsetof(struct type_result, single), 0, 0},
    {"number", "double", NULL, offsetof(struct type_result, number), 0, 0},
    {"enabled", "bool", NULL, offsetof(struct type_result, enabled), 0, 0},
    {"values", "int[]", NULL, offsetof(struct type_result, values), 3, 0},
    {"ratios", "double[]", NULL, offsetof(struct type_result, ratios), 2, 0},
    {"text", "char[]", NULL, offsetof(struct type_result, text), 16, 0},
    {"pointer", "char*", NULL, offsetof(struct type_result, pointer), 16, 0},
    {0}
};

static const struct pkgtool_http_field_rule invalid_responses[] = {
    {"code", "long long", NULL, sizeof(struct route_result), 0, 0},
    {0}
};

static const struct pkgtool_http_field_rule compact_responses[] = {
    {"prefix", "char[]", NULL,
     offsetof(struct compact_response, prefix), 4, 0},
    {"code", "int", NULL,
     offsetof(struct compact_response, code), 0, 0},
    {"suffix", "char[]", NULL,
     offsetof(struct compact_response, suffix), 4, 0},
    {"ratio", "double", NULL,
     offsetof(struct compact_response, ratio_storage), 0, 0},
    {0}
};

/**
 * @brief Allocates a test-owned request body and initializes its state.
 */
static struct pkgtool_http_message_request *test_request_allocate(
    const char *source, size_t length) {
    struct pkgtool_http_message_request *request =
        (struct pkgtool_http_message_request *)malloc(sizeof(*request));
    if (request == NULL)
        return NULL;
    if (pkgtool_http_message_request_init(request, source, length) != 0) {
        free(request);
        return NULL;
    }
    return request;
}

/**
 * @brief Releases a test-owned request body.
 */
static void test_request_deallocate(
    struct pkgtool_http_message_request *request) {
    if (request == NULL)
        return;
    (void)pkgtool_http_message_request_release(request);
    free(request);
}

/**
 * @brief Allocates a test-owned response body using request recognition.
 */
static struct pkgtool_http_message_response *test_response_allocate_from_request(
    const struct pkgtool_http_message_request *request) {
    struct pkgtool_http_message_response *response =
        (struct pkgtool_http_message_response *)malloc(sizeof(*response));
    if (response == NULL)
        return NULL;
    if (pkgtool_http_message_response_init(
            response, request, NULL) != 0) {
        free(response);
        return NULL;
    }
    return response;
}

/**
 * @brief Allocates a test-owned response body with an explicit format.
 */
static struct pkgtool_http_message_response *test_response_allocate(
    const char *request_type) {
    struct pkgtool_http_message_response *response =
        (struct pkgtool_http_message_response *)malloc(sizeof(*response));
    if (response == NULL)
        return NULL;
    if (pkgtool_http_message_response_init(
            response, NULL, request_type) != 0) {
        free(response);
        return NULL;
    }
    return response;
}

/**
 * @brief Releases a test-owned response body.
 */
static void test_response_deallocate(
    struct pkgtool_http_message_response *response) {
    if (response == NULL)
        return;
    (void)pkgtool_http_message_response_release(response);
    free(response);
}

/**
 * @brief Handles the schema-bound route test.
 *
 * @param argc Argument count.
 * @param argv Framework-owned arguments.
 * @param response_count Response count.
 *
 * @return Allocated route result or NULL.
 */
static void *route_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)status;
    struct route_result *result;
    const int *scores;
    const char *name;
    int64_t id;
    size_t count;
    ++route_handler_calls;
    if (argc != 6 || argv == NULL || response_count == NULL)
        return NULL;
    memcpy(&id, &argv[0].data, sizeof(id));
    name = (const char *)(uintptr_t)argv[1].data;
    scores = (const int *)(uintptr_t)argv[2].data;
    count = (size_t)argv[2].length;
    if (name == NULL || scores == NULL || count < 2U)
        return NULL;
    result = (struct route_result *)calloc(1U, sizeof(*result));
    if (result == NULL)
        return NULL;
    result->code = (long long)id;
    result->scores[0] = scores[0];
    result->scores[1] = scores[1];
    snprintf(result->message, sizeof(result->message), "%s:%zu", name, count);
    result->detail = result->message;
    *response_count = 1;
    return result;
}

/**
 * @brief Ends one route result allocation.
 *
 * @param response Original handler response.
 *
 * @return Returns 0 after freeing.
 */
static int route_end(void *response) {
    ++route_end_calls;
    route_last_response = response;
    free(response);
    return 0;
}

/**
 * @brief Returns two top-level response structures.
 *
 * @param argc Argument count.
 * @param argv Framework-owned arguments.
 * @param response_count Response count.
 *
 * @return Allocated result array or NULL.
 */
static void *route_array_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)status;
    struct route_result *results;
    (void)argc;
    (void)argv;
    results = (struct route_result *)calloc(2U, sizeof(*results));
    if (results == NULL)
        return NULL;
    results[0].code = 1;
    results[1].code = 2;
    *response_count = 2;
    return results;
}

/**
 * @brief Ends one top-level route result array.
 *
 * @param response Original handler response.
 *
 * @return Returns 0 after freeing.
 */
static int route_array_end(void *response) {
    ++route_array_end_calls;
    free(response);
    return 0;
}

/**
 * @brief Exercises every supported scalar and array input type.
 *
 * @param argc Argument count.
 * @param argv Framework-owned arguments.
 * @param response_count Response count.
 *
 * @return Allocated typed result or NULL.
 */
static void *type_route_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)status;
    struct type_result *result;
    int64_t signed_int;
    int64_t wide;
    float single;
    uint32_t single_bits;
    double number;
    const int *values;
    const double *ratios;
    const char *text;
    if (argc != 10 || argv == NULL || response_count == NULL)
        return NULL;
    result = (struct type_result *)calloc(1U, sizeof(*result));
    if (result == NULL)
        return NULL;
    result->letter = (char)argv[0].data;
    memcpy(&signed_int, &argv[1].data, sizeof(signed_int));
    result->signed_int = (int)signed_int;
    result->unsigned_int = (unsigned int)argv[2].data;
    memcpy(&wide, &argv[3].data, sizeof(wide));
    result->wide = wide;
    single_bits = (uint32_t)argv[4].data;
    memcpy(&single, &single_bits, sizeof(single));
    result->single = single;
    memcpy(&number, &argv[5].data, sizeof(number));
    result->number = number;
    result->enabled = argv[6].data != 0U;
    values = (const int *)(uintptr_t)argv[7].data;
    ratios = (const double *)(uintptr_t)argv[8].data;
    text = (const char *)(uintptr_t)argv[9].data;
    if (values == NULL || ratios == NULL || text == NULL ||
        argv[7].length != 3U || argv[8].length != 2U)
        goto failure;
    memcpy(result->values, values, sizeof(result->values));
    memcpy(result->ratios, ratios, sizeof(result->ratios));
    snprintf(result->text, sizeof(result->text), "%s", text);
    result->pointer = result->text;
    *response_count = 1;
    return result;
failure:
    free(result);
    return NULL;
}

/**
 * @brief Ends one typed route response.
 *
 * @param response Original handler response.
 *
 * @return Returns 0 after freeing.
 */
static int type_route_end(void *response) {
    ++type_route_end_calls;
    free(response);
    return 0;
}

/**
 * @brief Returns a valid empty top-level result.
 *
 * @param argc Argument count.
 * @param argv Framework-owned arguments.
 * @param response_count Response count.
 *
 * @return Always returns NULL with response_count zero.
 */
static void *empty_route_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)status;
    (void)argc;
    (void)argv;
    *response_count = 0;
    return NULL;
}

/**
 * @brief Returns one business error with a handler-selected HTTP status.
 */
static void *business_status_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct route_result *result;
    int64_t requested;
    if (argc != 1 || argv == NULL || response_count == NULL ||
        status == NULL)
        return NULL;
    memcpy(&requested, &argv[0].data, sizeof(requested));
    if (requested != 401 && requested != 403 && requested != 404)
        return NULL;
    if (pkgtool_http_status_set_code(status, (int)requested) != 0)
        return NULL;
    result = (struct route_result *)calloc(1U, sizeof(*result));
    if (result == NULL)
        return NULL;
    result->code = requested;
    *response_count = 1;
    return result;
}

/**
 * @brief Releases one business-status response.
 */
static int business_status_end(void *response) {
    ++business_status_end_calls;
    free(response);
    return 0;
}

/**
 * @brief Verifies flattened object-array handler arguments.
 */
static void *array_login_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    const char *name0;
    const char *password0;
    const char *name1;
    const char *password1;
    (void)status;
    if (argc != 4 || argv == NULL || response_count == NULL) {
        *response_count = -1;
        return NULL;
    }
    name0 = (const char *)(uintptr_t)argv[0].data;
    password0 = (const char *)(uintptr_t)argv[1].data;
    name1 = (const char *)(uintptr_t)argv[2].data;
    password1 = (const char *)(uintptr_t)argv[3].data;
    array_login_ok =
        name0 != NULL && password0 != NULL &&
        name1 != NULL && password1 != NULL &&
        strcmp(name0, "alice") == 0 &&
        strcmp(password0, "alpha") == 0 &&
        strcmp(name1, "bob") == 0 &&
        strcmp(password1, "beta") == 0;
    if (!array_login_ok) {
        *response_count = -1;
        return NULL;
    }
    *response_count = 0;
    return NULL;
}

/**
 * @brief Detects an unexpected end call for the empty route.
 *
 * @param response Expected NULL.
 *
 * @return Returns 0.
 */
static int empty_route_end(void *response) {
    (void)response;
    ++empty_route_end_calls;
    return 0;
}

/**
 * @brief Builds one bounded POST request for an explicit path.
 *
 * @param output Output request buffer.
 * @param capacity Output capacity.
 * @param path Request path.
 * @param content_type Content-Type header value.
 * @param body Request body.
 *
 * @return Request byte count or -1 on formatting failure.
 */
static int make_post_to(char *output, size_t capacity, const char *path,
                        const char *content_type, const char *body) {
    int length = snprintf(
        output, capacity,
        "POST %s HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "\r\n"
        "%s",
        path, content_type, strlen(body), body);
    return length <= 0 || (size_t)length >= capacity ? -1 : length;
}

/**
 * @brief Builds one bounded POST request for /api/items.
 *
 * @param output Output request buffer.
 * @param capacity Output capacity.
 * @param content_type Content-Type header value.
 * @param body Request body.
 *
 * @return Request byte count or -1 on formatting failure.
 */
static int make_post(char *output, size_t capacity, const char *content_type,
                     const char *body) {
    return make_post_to(
        output, capacity, "/api/items", content_type, body);
}

/**
 * @brief Runs GET extraction, raw-header and malformed-string checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_get(void) {
    static const char request_text[] =
        "GET /api/projects/project.alpha?"
        "index=12&enabled=true&ratio=1.5&name=hello%20world HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "X-Raw: a+b%20c\r\n"
        "\r\n";
    static const char bad_percent[] =
        "GET /?name=bad%ZZ HTTP/1.1\r\n\r\n";
    struct pkgtool_http_message_request *request = test_request_allocate(
        request_text, sizeof(request_text) - 1U);
    struct pkgtool_http_message_request *bad = test_request_allocate(
        bad_percent, sizeof(bad_percent) - 1U);
    char text[32];
    char exact[12];
    char undersized[11];
    size_t length;
    int64_t *integer;
    double *number;
    int *boolean;
    int result = 0;
    if (request == NULL || bad == NULL ||
        pkgtool_http_message_request_state(request) != 1 ||
        strcmp(pkgtool_http_message_request_method(request), "GET") != 0 ||
        strcmp(pkgtool_http_message_request_path(request),
               "/api/projects/project.alpha") != 0 ||
        strcmp(pkgtool_http_message_request_query(request),
               "index=12&enabled=true&ratio=1.5&name=hello%20world") != 0 ||
        pkgtool_http_message_request_string_length(
            request, "GET", "name", &length) != 0 ||
        length != 11U ||
        pkgtool_http_message_request_string_copy(
            request, "GET", "name", exact, sizeof(exact)) != 0 ||
        strcmp(exact, "hello world") != 0 ||
        pkgtool_http_message_request_string_copy(
            request, "GET", "name", undersized,
            sizeof(undersized)) == 0 ||
        (integer = pkgtool_http_message_request_get(
             request, "AUTO", "index", "int")) == NULL ||
        *integer != 12 ||
        (boolean = pkgtool_http_message_request_get(
             request, "GET", "enabled", "bool")) == NULL ||
        *boolean != 1 ||
        (number = pkgtool_http_message_request_get(
             request, "QUERY", "ratio", "double")) == NULL ||
        *number != 1.5 ||
        pkgtool_http_message_request_get(
            request, "GET", "index", "unsupported") != NULL ||
        pkgtool_http_message_request_string_copy(
            request, "HEADER", "X-Raw", text, sizeof(text)) != 0 ||
        strcmp(text, "a+b%20c") != 0 ||
        pkgtool_http_message_request_string_length(
            bad, "GET", "name", &length) == 0) {
        fprintf(stderr, "GET extraction failed\n");
        result = 1;
    }
    test_request_deallocate(bad);
    test_request_deallocate(request);
    return result;
}

/**
 * @brief Runs form extraction, declarative binding and atomic failure checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_form_binding(void) {
    static const char body[] =
        "index=8&na%6De=sandbox%2Edev&ratio=%31.5&enabled=true";
    char wire[512];
    int wire_length = make_post(
        wire, sizeof(wire),
        "application/x-www-form-urlencoded", body);
    struct pkgtool_http_message_request *request = wire_length < 0 ? NULL
        : test_request_allocate(wire, (size_t)wire_length);
    struct pkgtool_http_message_field fields[4];
    struct pkgtool_http_message_field failure[3];
    int64_t index_value = 0;
    int64_t atomic_index = 77;
    int enabled_value = 0;
    double ratio_value = 0.0;
    char name[32] = "unchanged";
    char tiny_name[4] = "old";
    size_t error_index = SIZE_MAX;
    size_t body_size = 0U;
    const void *body_pointer;
    int result = 0;
    if (request == NULL ||
        pkgtool_http_message_request_state(request) != 1 ||
        pkgtool_http_message_field_init(
            &fields[0], "index", "int", &index_value, 0U) != 0 ||
        pkgtool_http_message_field_set_required(&fields[0], 1) != 0 ||
        pkgtool_http_message_field_init(
            &fields[1], "name", "string", name, sizeof(name)) != 0 ||
        pkgtool_http_message_field_set_required(&fields[1], 1) != 0 ||
        pkgtool_http_message_field_init(
            &fields[2], "ratio", "double", &ratio_value, 0U) != 0 ||
        pkgtool_http_message_field_set_required(&fields[2], 1) != 0 ||
        pkgtool_http_message_field_init(
            &fields[3], "enabled", "bool", &enabled_value, 0U) != 0 ||
        pkgtool_http_message_request_bind(
            request, fields, 4U, &error_index) !=
            0 ||
        error_index != SIZE_MAX || index_value != 8 ||
        strcmp(name, "sandbox.dev") != 0 || ratio_value != 1.5 ||
        enabled_value != 1) {
        fprintf(stderr, "declarative form binding failed\n");
        result = 1;
        goto cleanup;
    }
    body_pointer = pkgtool_http_message_request_body(request, &body_size);
    if (body_pointer == NULL || body_size != sizeof(body) - 1U ||
        memcmp(body_pointer, body, body_size) != 0) {
        fprintf(stderr, "request body span failed\n");
        result = 1;
        goto cleanup;
    }
    if (pkgtool_http_message_field_init(
            &failure[0], "index", "int", &atomic_index, 0U) != 0 ||
        pkgtool_http_message_field_set_required(&failure[0], 1) != 0 ||
        pkgtool_http_message_field_init(
            &failure[1], "missing", "int", &index_value, 0U) != 0 ||
        pkgtool_http_message_field_set_required(&failure[1], 1) != 0 ||
        pkgtool_http_message_field_init(
            &failure[2], "name", "string", tiny_name,
            sizeof(tiny_name)) != 0 ||
        pkgtool_http_message_field_set_required(&failure[2], 1) != 0 ||
        pkgtool_http_message_request_bind(
            request, failure, 3U, &error_index) !=
            -2 ||
        error_index != 1U || atomic_index != 77 ||
        strcmp(tiny_name, "old") != 0) {
        fprintf(stderr, "atomic missing-field failure failed\n");
        result = 1;
        goto cleanup;
    }
    failure[1] = failure[0];
    if (pkgtool_http_message_request_bind(
            request, failure, 3U, &error_index) !=
            -4 ||
        error_index != 2U || atomic_index != 77 ||
        strcmp(tiny_name, "old") != 0) {
        fprintf(stderr, "atomic string-capacity failure failed\n");
        result = 1;
        goto cleanup;
    }
cleanup:
    test_request_deallocate(request);
    return result;
}

/**
 * @brief Runs JSON request typing and boundary checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_json_request(void) {
    static const char body[] =
        "{\"index\":-7,\"limit\":9,\"ratio\":1.5,\"enabled\":true,"
        "\"greeting\":\"A\\u0020B\",\"newline\":\"a\\nb\"}";
    static const char nul_string[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: 17\r\n"
        "\r\n"
        "{\"name\":\"\\u0000\"}";
    char wire[512];
    int wire_length = make_post(
        wire, sizeof(wire), "Application/JSON; charset=utf-8", body);
    struct pkgtool_http_message_request *request = wire_length < 0 ? NULL
        : test_request_allocate(wire, (size_t)wire_length);
    struct pkgtool_http_message_request *nul_request = test_request_allocate(
        nul_string, sizeof(nul_string) - 1U);
    static const struct pkgtool_http_field_rule raw_rule = {
        "raw", "char*", "RAW_BODY", 0U, 0U,
        PKGTOOL_HTTP_FIELD_REQUIRED};
    static const struct pkgtool_http_field_rule invalid_raw_rule = {
        "raw", "int", "RAW_BODY", 0U, 0U,
        PKGTOOL_HTTP_FIELD_REQUIRED};
    struct pkgtool_http_argument raw_argument = {0};
    char greeting[8];
    char newline[8];
    size_t length;
    int64_t *integer;
    uint64_t *unsigned_integer;
    double *number;
    int *boolean;
    int result = 0;
    if (request == NULL || nul_request == NULL ||
        (integer = pkgtool_http_message_request_get(
             request, "AUTO", "index", "int")) == NULL ||
        *integer != -7 ||
        (unsigned_integer = pkgtool_http_message_request_get(
             request, "JSON", "limit", "uint64")) == NULL ||
        *unsigned_integer != 9U ||
        (number = pkgtool_http_message_request_get(
             request, "POST", "ratio", "double")) == NULL ||
        *number != 1.5 ||
        (boolean = pkgtool_http_message_request_get(
             request, "JSON", "enabled", "bool")) == NULL ||
        *boolean != 1 ||
        pkgtool_http_message_request_string_length(
            request, "JSON", "greeting", &length) != 0 ||
        length != 3U ||
        pkgtool_http_message_request_string_copy(
            request, "JSON", "greeting", greeting,
            sizeof(greeting)) != 0 ||
        strcmp(greeting, "A B") != 0 ||
        pkgtool_http_message_request_string_copy(
            request, "JSON", "newline", newline,
            sizeof(newline)) != 0 ||
        strcmp(newline, "a\nb") != 0 ||
        pkgtool_http_message_request_get(
            request, "JSON", "ratio", "int") != NULL ||
        pkgtool_http_message_request_string_length(
            nul_request, "JSON", "name", &length) == 0 ||
        pkgtool_http_field_rule_validate_request(&raw_rule) != 0 ||
        pkgtool_http_field_rule_validate_request(&invalid_raw_rule) == 0 ||
        pkgtool_http_message_request_bind_argument(
            request, &raw_rule, &raw_argument) != 0 ||
        raw_argument.length != sizeof(body) - 1U ||
        strcmp(
            (const char *)(uintptr_t)raw_argument.data, body) != 0) {
        fprintf(stderr, "JSON request extraction failed\n");
        result = 1;
    }
    free((void *)(uintptr_t)raw_argument.data);
    test_request_deallocate(nul_request);
    test_request_deallocate(request);
    return result;
}

/**
 * @brief Runs format recognition, auto-growth and key-value serialization checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_response(void) {
    static const char json_request[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/json\r\n"
        "Accept: application/x-www-form-urlencoded;q=0.9, "
        "application/json;q=0.5\r\n"
        "Content-Length: 2\r\n"
        "\r\n"
        "{}";
    static const char long_text[] =
        "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz"
        "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz"
        "abcdefghijklmnopqrstuvwxyz";
    struct pkgtool_http_message_request *request = test_request_allocate(
        json_request, sizeof(json_request) - 1U);
    struct pkgtool_http_message_response *response = test_response_allocate_from_request(request);
    struct pkgtool_http_message_response *json_response =
        test_response_allocate("JSON");
    const char *body;
    size_t body_size = 0U;
    int result = 0;
    if (request == NULL || response == NULL || json_response == NULL ||
        pkgtool_http_message_response_format(response) !=
            2 ||
        strcmp(pkgtool_http_message_response_content_type(response),
               "application/x-www-form-urlencoded") != 0 ||
        pkgtool_http_message_response_format(json_response) !=
            1 ||
        pkgtool_http_message_response_set_string(
            response, "a b", "x&y") != 0 ||
        pkgtool_http_message_response_set_int(response, "count", 8) != 0 ||
        pkgtool_http_message_response_set_bool(response, "enabled", 1) != 0 ||
        pkgtool_http_message_response_count(response) != 3U ||
        (body = pkgtool_http_message_response_body(response, &body_size)) == NULL ||
        body_size != strlen("a+b=x%26y&count=8&enabled=true") ||
        strcmp(body, "a+b=x%26y&count=8&enabled=true") != 0 ||
        pkgtool_http_message_response_set_int(json_response, "code", 201) != 0 ||
        pkgtool_http_message_response_set_uint(
            json_response, "limit", 9U) != 0 ||
        pkgtool_http_message_response_set_double(
            json_response, "ratio", 1.5) != 0 ||
        pkgtool_http_message_response_set_bool(
            json_response, "ok", 1) != 0 ||
        pkgtool_http_message_response_set_string(
            json_response, "message", "line\n\"quoted\"") != 0 ||
        pkgtool_http_message_response_set_null(json_response, "none") != 0 ||
        pkgtool_http_message_response_set_json(
            json_response, "nested", "[1,2]", 5U) != 0 ||
        pkgtool_http_message_response_set_string(
            json_response, "message", "line\n\"quoted\"") != 0 ||
        (body = pkgtool_http_message_response_body(
             json_response, &body_size)) == NULL ||
        strcmp(
            body,
            "{\"code\":201,\"limit\":9,\"ratio\":1.5,\"ok\":true,"
            "\"message\":\"line\\n\\\"quoted\\\"\",\"none\":null,"
            "\"nested\":[1,2]}") != 0) {
        fprintf(stderr, "response key-value serialization failed\n");
        result = 1;
        goto cleanup;
    }
    if (pkgtool_http_message_response_set_string(
            json_response, "long", long_text) != 0 ||
        pkgtool_http_message_response_set_json(
            json_response, "bad", "{", 1U) == 0 ||
        pkgtool_http_message_response_set_double(
            json_response, "bad_double", NAN) == 0 ||
        pkgtool_http_message_response_count(json_response) != 8U ||
        (body = pkgtool_http_message_response_body(
             json_response, &body_size)) == NULL ||
        strstr(body, long_text) == NULL ||
        pkgtool_http_message_response_body_copy(
            json_response, json_response == NULL ? NULL : (char[8]){0},
            8U) == 0 ||
        pkgtool_http_message_response_remove(json_response, "limit") != 1 ||
        pkgtool_http_message_response_remove(json_response, "limit") != 0 ||
        pkgtool_http_message_response_count(json_response) != 7U ||
        pkgtool_http_message_response_clear(json_response) != 0 ||
        pkgtool_http_message_response_count(json_response) != 0U ||
        (body = pkgtool_http_message_response_body(
             json_response, &body_size)) == NULL ||
        body_size != 2U || strcmp(body, "{}") != 0) {
        fprintf(stderr, "response growth or replacement failed\n");
        result = 1;
    }
cleanup:
    test_response_deallocate(json_response);
    test_response_deallocate(response);
    test_request_deallocate(request);
    return result;
}

/**
 * @brief Runs Accept quality, wildcard and Content-Type fallback checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_format_recognition(void) {
    static const char prefer_form[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/json\r\n"
        "Accept: application/json;q=0, "
        "application/x-www-form-urlencoded;q=0.7\r\n"
        "Content-Length: 2\r\n\r\n{}";
    static const char recognized_json[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/x-www-form-urlencoded\r\n"
        "Accept: text/html, application/json;q=0.4\r\n"
        "Content-Length: 2\r\n\r\n{}";
    static const char fallback_form[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/x-www-form-urlencoded\r\n"
        "Accept: application/xml\r\n"
        "Content-Length: 2\r\n\r\n{}";
    static const char wildcard_json[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/x-www-form-urlencoded\r\n"
        "Accept: */*\r\n"
        "Content-Length: 2\r\n\r\n{}";
    static const char zero_json[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/x-www-form-urlencoded\r\n"
        "Accept: application/json;q=0\r\n"
        "Content-Length: 2\r\n\r\n{}";
    static const char vendor_json[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Type: application/vnd.api+json\r\n"
        "Content-Length: 2\r\n\r\n{}";
    static const char body_form[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Length: 3\r\n\r\na=1";
    static const char body_json[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Length: 4\r\n\r\n {} ";
    static const char get_default[] = "GET / HTTP/1.1\r\n\r\n";
    struct pkgtool_http_message_request *requests[9];
    struct pkgtool_http_message_response *responses[9];
    int expected[9] = {
        2,
        1,
        2,
        1,
        2,
        1,
        2,
        1,
        1,
    };
    static const char *wire[9] = {
        prefer_form, recognized_json, fallback_form,
        wildcard_json, zero_json, vendor_json,
        body_form, body_json, get_default,
    };
    static const size_t wire_size[9] = {
        sizeof(prefer_form), sizeof(recognized_json), sizeof(fallback_form),
        sizeof(wildcard_json), sizeof(zero_json), sizeof(vendor_json),
        sizeof(body_form), sizeof(body_json), sizeof(get_default),
    };
    size_t index;
    int result = 0;
    for (index = 0U; index < 9U; ++index) {
        requests[index] = test_request_allocate(
            wire[index], wire_size[index] - 1U);
        responses[index] = test_response_allocate_from_request(requests[index]);
        if (requests[index] == NULL || responses[index] == NULL ||
            pkgtool_http_message_request_state(requests[index]) !=
                1 ||
            pkgtool_http_message_response_format(responses[index]) !=
                expected[index]) {
            fprintf(
                stderr, "format recognition failed at %zu: state=%d format=%d expected=%d\n",
                index, pkgtool_http_message_request_state(requests[index]),
                responses[index] == NULL ? 0
                    : pkgtool_http_message_response_format(responses[index]),
                expected[index]);
            result = 1;
        }
    }
    for (index = 0U; index < 9U; ++index) {
        test_response_deallocate(responses[index]);
        test_request_deallocate(requests[index]);
    }
    return result;
}

/**
 * @brief Produces one compact response with no artificial field alignment.
 */
static void *compact_response_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct compact_response *response;
    double ratio = 1.5;
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL)
        return NULL;
    response = (struct compact_response *)calloc(1U, sizeof(*response));
    if (response == NULL)
        return NULL;
    memcpy(response->prefix, "abc", sizeof("abc"));
    response->code = 7;
    memcpy(response->suffix, "xyz", sizeof("xyz"));
    memcpy(response->ratio_storage, &ratio, sizeof(ratio));
    *response_count = 1;
    return response;
}

/**
 * @brief Releases one compact response.
 */
static int compact_response_end(void *response) {
    ++compact_response_end_calls;
    free(response);
    return 0;
}

/**
 * @brief Produces repeated empty JSON objects without a response schema.
 */
static void *empty_schema_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    (void)argc;
    (void)argv;
    (void)status;
    if (response_count == NULL)
        return NULL;
    *response_count = 3;
    return malloc(1U);
}

/**
 * @brief Releases one empty-schema response allocation.
 */
static int empty_schema_end(void *response) {
    ++empty_schema_end_calls;
    free(response);
    return 0;
}

/**
 * @brief Verifies compact response layouts and NULL field-rule arrays.
 *
 * @return 0 on success; 1 on failure.
 */
static int test_relaxed_schema_contract(void) {
    static const char compact_wire[] =
        "GET /api/compact HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";
    static const char empty_wire[] =
        "GET /api/empty-schema HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";
    struct pkgtool_http_message_route_registry registry;
    struct pkgtool_http_registration compact_registration;
    struct pkgtool_http_registration empty_registration;
    struct pkgtool_http_message_request *compact_request = NULL;
    struct pkgtool_http_message_request *empty_request = NULL;
    char compact_output[256];
    char empty_output[256];
    size_t compact_length = 0U;
    size_t empty_length = 0U;
    size_t null_count = SIZE_MAX;
    const char *content_type = NULL;
    int compact_status = 0;
    int empty_status = 0;
    int result = 1;
    memset(&registry, 0, sizeof(registry));
    if (pkgtool_http_field_rule_count(NULL, &null_count) != 0 ||
        null_count != 0U ||
        pkgtool_http_message_route_registry_init(&registry) != 0 ||
        pkgtool_http_registration_init(
            &compact_registration, "GET", "/api/compact", NULL,
            compact_responses, sizeof(struct compact_response),
            compact_response_handler, compact_response_end) != 0 ||
        pkgtool_http_registration_init(
            &empty_registration, "GET", "/api/empty-schema", NULL,
            NULL, 0U, empty_schema_handler, empty_schema_end) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &compact_registration) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &empty_registration) != 0)
        goto cleanup;
    compact_request = test_request_allocate(
        compact_wire, sizeof(compact_wire) - 1U);
    empty_request = test_request_allocate(
        empty_wire, sizeof(empty_wire) - 1U);
    if (compact_request == NULL || empty_request == NULL ||
        pkgtool_http_message_route_registry_dispatch(
            &registry, compact_request, compact_output,
            sizeof(compact_output), &compact_length, &content_type,
            &compact_status) != 0 ||
        compact_length != strlen(
            "{\"prefix\":\"abc\",\"code\":7,\"suffix\":\"xyz\","
            "\"ratio\":1.5}") ||
        strcmp(
            compact_output,
            "{\"prefix\":\"abc\",\"code\":7,\"suffix\":\"xyz\","
            "\"ratio\":1.5}") != 0 ||
        compact_status != 200 ||
        pkgtool_http_message_route_registry_dispatch(
            &registry, empty_request, empty_output,
            sizeof(empty_output), &empty_length, &content_type,
            &empty_status) != 0 ||
        empty_length != sizeof("[{},{},{}]") - 1U ||
        strcmp(empty_output, "[{},{},{}]") != 0 ||
        empty_status != 200 ||
        compact_response_end_calls != 1 ||
        empty_schema_end_calls != 1)
        goto cleanup;
    result = 0;

cleanup:
    test_request_deallocate(empty_request);
    test_request_deallocate(compact_request);
    (void)pkgtool_http_message_route_registry_release(&registry);
    if (result != 0)
        fprintf(stderr, "relaxed response schema contract failed\n");
    return result;
}

/**
 * @brief Runs schema registration, ordered argv and structure serialization.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_route_dispatch(void) {
    static const char json_body[] =
        "{\"id\":42,\"name\":\"alice\","
        "\"scores\":[90,85,100]}";
    static const char form_body[] =
        "id=7&name=bob&scores=1&scores=2&scores=3";
    static const char type_body[] =
        "{\"letter\":65,\"signed_int\":-3,"
        "\"unsigned_int\":4000000000,\"wide\":9000000000,"
        "\"single\":1.25,\"number\":2.5,\"enabled\":true,"
        "\"values\":[1,2,3],\"ratios\":[3.5,4.5],"
        "\"text\":\"hello\"}";
    static const char array_login_body[] =
        "[{\"name\":\"alice\",\"password\":\"alpha\"},"
        "{\"name\":\"bob\",\"password\":\"beta\"}]";
    struct pkgtool_http_registration registration;
    struct pkgtool_http_registration list_registration;
    struct pkgtool_http_registration type_registration;
    struct pkgtool_http_registration empty_registration;
    struct pkgtool_http_registration business_status_registration;
    struct pkgtool_http_registration array_login_registration;
    struct pkgtool_http_registration invalid_registration;
    struct pkgtool_http_registration request_trailer_registration;
    struct pkgtool_http_message_route_registry registry;
    char json_wire[512];
    char form_wire[512];
    char type_wire[768];
    char array_login_wire[768];
    char missing_wire[256];
    int json_length = make_post(
        json_wire, sizeof(json_wire), "application/json", json_body);
    int form_length = make_post(
        form_wire, sizeof(form_wire),
        "application/x-www-form-urlencoded", form_body);
    int type_length = make_post_to(
        type_wire, sizeof(type_wire), "/api/types", "application/json",
        type_body);
    int missing_length = make_post(
        missing_wire, sizeof(missing_wire), "application/json",
        "{\"id\":1}");
    int array_login_length = make_post_to(
        array_login_wire, sizeof(array_login_wire), "/api/login-array",
        "application/json", array_login_body);
    struct pkgtool_http_message_request *json_request;
    struct pkgtool_http_message_request *form_request;
    struct pkgtool_http_message_request *list_request;
    struct pkgtool_http_message_request *type_request;
    struct pkgtool_http_message_request *empty_request;
    struct pkgtool_http_message_request *missing_request;
    struct pkgtool_http_message_request *array_login_request;
    char output[512];
    size_t output_length;
    const char *content_type = NULL;
    int status;
    int http_status = 0;
    int result = 0;
    if (pkgtool_http_message_route_registry_init(&registry) != 0 ||
        json_length < 0 || form_length < 0 || type_length < 0 ||
        array_login_length < 0 ||
        missing_length < 0 ||
        pkgtool_http_registration_init(
            &registration, "POST", "/api/items", route_requests,
            route_responses, sizeof(struct route_result),
            route_handler, route_end) != 0 ||
        pkgtool_http_registration_get_abi_version(&registration) != 3U ||
        pkgtool_http_registration_init(
            &list_registration, "GET", "/api/list", no_requests,
            list_responses, sizeof(struct route_result),
            route_array_handler, route_array_end) != 0 ||
        pkgtool_http_registration_init(
            &type_registration, "POST", "/api/types", type_requests,
            type_responses, sizeof(struct type_result),
            type_route_handler, type_route_end) != 0 ||
        pkgtool_http_registration_init(
            &empty_registration, "GET", "/api/empty", no_requests,
            list_responses, sizeof(struct route_result),
            empty_route_handler, empty_route_end) != 0 ||
        pkgtool_http_registration_init(
            &business_status_registration, "GET", "/api/business-status",
            business_status_requests, list_responses,
            sizeof(struct route_result), business_status_handler,
            business_status_end) != 0 ||
        pkgtool_http_registration_init(
            &array_login_registration, "POST", "/api/login-array",
            array_login_requests, no_requests,
            sizeof(struct route_result), array_login_handler, route_end) != 0 ||
        pkgtool_http_registration_init(
            &invalid_registration, "GET", "/api/invalid", no_requests,
            invalid_responses, sizeof(struct route_result),
            empty_route_handler, empty_route_end) != 0 ||
        pkgtool_http_registration_init(
            &request_trailer_registration, "GET", "/api/request-trailer",
            request_trailers, list_responses, sizeof(struct route_result),
            empty_route_handler, empty_route_end) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &invalid_registration) == 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &request_trailer_registration) == 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &registration) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &registration) == 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &list_registration) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &type_registration) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &empty_registration) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &business_status_registration) != 0 ||
        pkgtool_http_message_route_registry_register(
            &registry, &array_login_registration) != 0 ||
        pkgtool_http_message_route_registry_count(&registry) != 6U) {
        fprintf(stderr, "route registration failed\n");
        return 1;
    }
    json_request = test_request_allocate(
        json_wire, (size_t)json_length);
    form_request = test_request_allocate(
        form_wire, (size_t)form_length);
    list_request = test_request_allocate(
        "GET /api/list HTTP/1.1\r\n\r\n",
        sizeof("GET /api/list HTTP/1.1\r\n\r\n") - 1U);
    type_request = test_request_allocate(
        type_wire, (size_t)type_length);
    empty_request = test_request_allocate(
        "GET /api/empty HTTP/1.1\r\n\r\n",
        sizeof("GET /api/empty HTTP/1.1\r\n\r\n") - 1U);
    missing_request = test_request_allocate(
        missing_wire, (size_t)missing_length);
    array_login_request = test_request_allocate(
        array_login_wire, (size_t)array_login_length);
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, json_request, output, sizeof(output),
        &output_length, &content_type, &http_status);
    if (json_request == NULL || form_request == NULL || list_request == NULL ||
        type_request == NULL || empty_request == NULL ||
        missing_request == NULL || array_login_request == NULL ||
        status != 0 || http_status != 200 ||
        strcmp(content_type, "application/json") != 0 ||
        strcmp(
            output,
            "{\"code\":42,\"scores\":[90,85],"
            "\"message\":\"alice:3\",\"detail\":\"alice:3\"}") != 0 ||
        output_length != strlen(output) || route_handler_calls != 1 ||
        route_end_calls != 1 || route_last_response == NULL) {
        fprintf(
            stderr, "JSON route dispatch failed: status=%d output=%s\n",
            status, output);
        result = 1;
        goto cleanup;
    }
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, form_request, output, sizeof(output),
        &output_length, &content_type, &http_status);
    if (status != 0 || http_status != 200 ||
        strcmp(
            output,
            "{\"code\":7,\"scores\":[1,2],"
            "\"message\":\"bob:3\",\"detail\":\"bob:3\"}") != 0 ||
        route_handler_calls != 2 || route_end_calls != 2) {
        fprintf(
            stderr, "repeated form array dispatch failed: status=%d output=%s\n",
            status, output);
        result = 1;
        goto cleanup;
    }
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, empty_request, output, sizeof(output),
        &output_length, &content_type, &http_status);
    if (status != 0 || http_status != 200 || strcmp(output, "[]") != 0 ||
        empty_route_end_calls != 0) {
        fprintf(
            stderr, "empty route dispatch failed: status=%d output=%s\n",
            status, output);
        result = 1;
        goto cleanup;
    }
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, type_request, output, sizeof(output),
        &output_length, &content_type, &http_status);
    if (status != 0 || http_status != 200 ||
        strcmp(
            output,
            "{\"letter\":65,\"signed_int\":-3,"
            "\"unsigned_int\":4000000000,\"wide\":9000000000,"
            "\"single\":1.25,\"number\":2.5,\"enabled\":true,"
            "\"values\":[1,2,3],\"ratios\":[3.5,4.5],"
            "\"text\":\"hello\",\"pointer\":\"hello\"}") != 0 ||
        type_route_end_calls != 1) {
        fprintf(
            stderr, "typed input/output route failed: status=%d output=%s\n",
            status, output);
        result = 1;
        goto cleanup;
    }
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, list_request, output, sizeof(output),
        &output_length, &content_type, &http_status);
    if (status != 0 || http_status != 200 ||
        strcmp(
            output,
            "[{\"code\":1},{\"code\":2}]") != 0 ||
        route_array_end_calls != 1) {
        fprintf(
            stderr, "top-level response array dispatch failed: status=%d output=%s\n",
            status, output);
        result = 1;
    }
    {
        static const int business_codes[] = {401, 403, 404};
        size_t business_index;
        for (business_index = 0U;
             business_index < sizeof(business_codes) / sizeof(business_codes[0]);
             ++business_index) {
            char business_wire[128];
            char expected_output[32];
            struct pkgtool_http_message_request *business_request;
            int business_length = snprintf(
                business_wire, sizeof(business_wire),
                "GET /api/business-status?status=%d HTTP/1.1\r\n\r\n",
                business_codes[business_index]);
            business_request = business_length > 0
                ? test_request_allocate(
                    business_wire, (size_t)business_length) : NULL;
            status = business_request == NULL ? -1 :
                pkgtool_http_message_route_registry_dispatch(
                    &registry, business_request, output, sizeof(output),
                    &output_length, &content_type, &http_status);
            snprintf(
                expected_output, sizeof(expected_output),
                "{\"code\":%d}", business_codes[business_index]);
            if (status != 0 ||
                http_status != business_codes[business_index] ||
                strcmp(output, expected_output) != 0 ||
                business_status_end_calls !=
                    (int)business_index + 1) {
                fprintf(
                    stderr,
                    "business status dispatch failed: route=%d http=%d output=%s\n",
                    status, http_status, output);
                result = 1;
            }
            test_request_deallocate(business_request);
            if (result != 0)
                break;
        }
    }
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, array_login_request, output, sizeof(output),
        &output_length, &content_type, &http_status);
    if (status != 0 || http_status != 200 ||
        strcmp(output, "[]") != 0 || !array_login_ok) {
        fprintf(
            stderr,
            "flattened JSON object-array arguments failed: route=%d http=%d\n",
            status, http_status);
        result = 1;
    }
    status = pkgtool_http_message_route_registry_dispatch(
        &registry, missing_request, output, sizeof(output), &output_length,
        &content_type, &http_status);
    if (status != -3 || route_handler_calls != 2 || route_end_calls != 2) {
        fprintf(stderr, "missing required argument handling failed\n");
        result = 1;
    }
cleanup:
    test_request_deallocate(array_login_request);
    test_request_deallocate(missing_request);
    test_request_deallocate(empty_request);
    test_request_deallocate(type_request);
    test_request_deallocate(list_request);
    test_request_deallocate(form_request);
    test_request_deallocate(json_request);
    if (pkgtool_http_message_route_registry_unregister(
            &registry, "POST", "/api/items") != 1 ||
        pkgtool_http_message_route_registry_unregister(
            &registry, "GET", "/api/list") != 1 ||
        pkgtool_http_message_route_registry_unregister(
            &registry, "POST", "/api/types") != 1 ||
        pkgtool_http_message_route_registry_unregister(
            &registry, "GET", "/api/empty") != 1 ||
        pkgtool_http_message_route_registry_unregister(
            &registry, "GET", "/api/business-status") != 1 ||
        pkgtool_http_message_route_registry_unregister(
            &registry, "POST", "/api/login-array") != 1 ||
        pkgtool_http_message_route_registry_unregister(
            &registry, "GET", "/api/list") != 0 ||
        pkgtool_http_message_route_registry_count(&registry) != 0U)
        result = 1;
    if (pkgtool_http_message_route_registry_release(&registry) != 0)
        result = 1;
    return result;
}

/**
 * @brief Runs incomplete, duplicate-length and chunked-marker checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
static int test_invalid_wire(void) {
    static const char incomplete[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Length: 10\r\n"
        "Expect: 100-continue\r\n"
        "\r\n"
        "abc";
    static const char trace[] = "TRACE / HTTP/1.1\r\n\r\n";
    static const char duplicate_length[] =
        "POST /api HTTP/1.1\r\n"
        "Content-Length: 0\r\n"
        "Content-Length: 0\r\n"
        "\r\n";
    static const char transfer_encoding[] =
        "POST /api HTTP/1.1\r\n"
        "Transfer-Encoding: chunked\r\n"
        "\r\n";
    static const char unsupported_transfer_encoding[] =
        "POST /api HTTP/1.1\r\n"
        "Transfer-Encoding: gzip\r\n"
        "\r\n";
    static const char invalid_header_name[] =
        "GET / HTTP/1.1\r\n"
        "Bad Header: value\r\n"
        "\r\n";
    static const char invalid_header_value[] =
        "GET / HTTP/1.1\r\n"
        "X-Test: ok\x01"
        "bad\r\n"
        "\r\n";
    static const char invalid_target[] =
        "GET /bad\x01"
        "path HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";
    struct pkgtool_http_message_request *incomplete_request = test_request_allocate(
        incomplete, sizeof(incomplete) - 1U);
    struct pkgtool_http_message_request *trace_request = test_request_allocate(
        trace, sizeof(trace) - 1U);
    struct pkgtool_http_message_request *duplicate_request = test_request_allocate(
        duplicate_length, sizeof(duplicate_length) - 1U);
    struct pkgtool_http_message_request *transfer_request = test_request_allocate(
        transfer_encoding, sizeof(transfer_encoding) - 1U);
    struct pkgtool_http_message_request *unsupported_transfer_request =
        test_request_allocate(
            unsupported_transfer_encoding,
            sizeof(unsupported_transfer_encoding) - 1U);
    struct pkgtool_http_message_request *invalid_name_request =
        test_request_allocate(
            invalid_header_name, sizeof(invalid_header_name) - 1U);
    struct pkgtool_http_message_request *invalid_value_request =
        test_request_allocate(
            invalid_header_value, sizeof(invalid_header_value) - 1U);
    struct pkgtool_http_message_request *invalid_target_request =
        test_request_allocate(
            invalid_target, sizeof(invalid_target) - 1U);
    int result = 0;
    if (incomplete_request == NULL || trace_request == NULL ||
        duplicate_request == NULL || transfer_request == NULL ||
        unsupported_transfer_request == NULL ||
        invalid_name_request == NULL || invalid_value_request == NULL ||
        invalid_target_request == NULL ||
        pkgtool_http_message_request_state(incomplete_request) !=
            0 ||
        pkgtool_http_message_request_header(
            incomplete_request, "Expect") == NULL ||
        strcmp(
            pkgtool_http_message_request_header(
                incomplete_request, "Expect"),
            "100-continue") != 0 ||
        pkgtool_http_message_request_state(trace_request) !=
            -1 ||
        pkgtool_http_message_request_state(duplicate_request) !=
            -1 ||
        pkgtool_http_message_request_state(transfer_request) != 0 ||
        !pkgtool_http_message_get_transfer_chunked(
            pkgtool_http_message_request_get_message(
                transfer_request)) ||
        pkgtool_http_message_request_state(
            unsupported_transfer_request) != -1 ||
        pkgtool_http_message_request_state(invalid_name_request) != -1 ||
        pkgtool_http_message_request_state(invalid_value_request) != -1 ||
        pkgtool_http_message_request_state(invalid_target_request) != -1) {
        fprintf(stderr, "invalid wire boundary handling failed\n");
        result = 1;
    }
    test_request_deallocate(invalid_target_request);
    test_request_deallocate(invalid_value_request);
    test_request_deallocate(invalid_name_request);
    test_request_deallocate(unsupported_transfer_request);
    test_request_deallocate(transfer_request);
    test_request_deallocate(duplicate_request);
    test_request_deallocate(trace_request);
    test_request_deallocate(incomplete_request);
    return result;
}

/** @brief Returns the exact-route marker response. */
static void *hash_exact_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct route_result *response;
    (void)argc;
    (void)argv;
    (void)status;
    response = (struct route_result *)calloc(1U, sizeof(*response));
    if (response != NULL && response_count != NULL) {
        response->code = 101;
        *response_count = 1;
    }
    return response;
}

/** @brief Returns the template-route marker response. */
static void *hash_template_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct route_result *response;
    (void)argc;
    (void)argv;
    (void)status;
    response = (struct route_result *)calloc(1U, sizeof(*response));
    if (response != NULL && response_count != NULL) {
        response->code = 202;
        *response_count = 1;
    }
    return response;
}

/** @brief Returns the second-owner marker response. */
static void *hash_other_owner_handler(
    int argc, struct pkgtool_http_argument argv[], int *response_count,
    struct pkgtool_http_status *status) {
    struct route_result *response;
    (void)argc;
    (void)argv;
    (void)status;
    response = (struct route_result *)calloc(1U, sizeof(*response));
    if (response != NULL && response_count != NULL) {
        response->code = 303;
        *response_count = 1;
    }
    return response;
}

/**
 * @brief Releases one route-hash test response.
 *
 * @param response Response returned by a test handler.
 * @return Always zero.
 */
static int hash_route_end(void *response) {
    free(response);
    return 0;
}

/**
 * @brief Dispatches one owner-scoped GET and validates its response code.
 *
 * @param registry Test route registry.
 * @param owner Route owner.
 * @param path Request path.
 * @param expected_code Expected numeric response code.
 * @return 0 on match; 1 on failure.
 */
static int dispatch_hash_path(
    struct pkgtool_http_message_route_registry *registry, const void *owner,
    const char *path, long long expected_code) {
    struct pkgtool_http_message_request *request;
    char wire[256];
    char output[128];
    size_t output_length = 0U;
    const char *content_type = NULL;
    int http_status = 0;
    int length = snprintf(
        wire, sizeof(wire), "GET %s HTTP/1.1\r\n\r\n", path);
    int status;
    char expected[64];
    if (length <= 0 || (size_t)length >= sizeof(wire))
        return 1;
    request = test_request_allocate(wire, (size_t)length);
    if (request == NULL)
        return 1;
    status = pkgtool_http_message_route_registry_dispatch_owned(
        registry, request, output, sizeof(output), &output_length,
        &content_type, &http_status, owner);
    test_request_deallocate(request);
    (void)snprintf(
        expected, sizeof(expected), "{\"code\":%lld}", expected_code);
    return status == 0 && http_status == 200 &&
        strcmp(output, expected) == 0 ? 0 : 1;
}

/**
 * @brief Verifies exact route priority, owner isolation and hash removal.
 *
 * @return 0 on success; 1 on failure.
 */
static int test_route_hash_index(void) {
    struct pkgtool_http_message_route_registry registry;
    struct pkgtool_http_registration template_registration;
    struct pkgtool_http_registration exact_registration;
    struct pkgtool_http_registration other_registration;
    int owner_a = 0;
    int owner_b = 0;
    int index;
    int result = 1;
    if (pkgtool_http_message_route_registry_init(&registry) != 0 ||
        pkgtool_http_registration_init(
            &template_registration, "GET", "/hash/{id}", no_requests,
            list_responses, sizeof(struct route_result),
            hash_template_handler, hash_route_end) != 0 ||
        pkgtool_http_registration_init(
            &exact_registration, "GET", "/hash/fixed", no_requests,
            list_responses, sizeof(struct route_result),
            hash_exact_handler, hash_route_end) != 0 ||
        pkgtool_http_registration_init(
            &other_registration, "GET", "/hash/fixed", no_requests,
            list_responses, sizeof(struct route_result),
            hash_other_owner_handler, hash_route_end) != 0 ||
        pkgtool_http_message_route_registry_register_owned(
            &registry, &template_registration, &owner_a) != 0 ||
        pkgtool_http_message_route_registry_register_owned(
            &registry, &exact_registration, &owner_a) != 0 ||
        pkgtool_http_message_route_registry_register_owned(
            &registry, &other_registration, &owner_b) != 0 ||
        dispatch_hash_path(&registry, &owner_a, "/hash/fixed", 101) != 0 ||
        dispatch_hash_path(&registry, &owner_a, "/hash/value", 202) != 0 ||
        dispatch_hash_path(&registry, &owner_b, "/hash/fixed", 303) != 0 ||
        pkgtool_http_message_route_registry_unregister_scoped(
            &registry, "GET", "/hash/fixed", &owner_a) != 1 ||
        dispatch_hash_path(&registry, &owner_a, "/hash/fixed", 202) != 0 ||
        dispatch_hash_path(&registry, &owner_b, "/hash/fixed", 303) != 0 ||
        pkgtool_http_message_route_registry_unregister_owner(
            &registry, &owner_a) != 1 ||
        pkgtool_http_message_route_registry_unregister_owner(
            &registry, &owner_b) != 1)
        goto cleanup;
    for (index = 0; index < 64; ++index) {
        char path[64];
        (void)snprintf(
            path, sizeof(path), "/hash/collision/%d", index);
        if (pkgtool_http_registration_init(
                &exact_registration, "GET", path, no_requests,
                list_responses, sizeof(struct route_result),
                hash_exact_handler, hash_route_end) != 0 ||
            pkgtool_http_message_route_registry_register_owned(
                &registry, &exact_registration, &owner_a) != 0)
            goto cleanup;
    }
    if (dispatch_hash_path(
            &registry, &owner_a, "/hash/collision/63", 101) != 0 ||
        pkgtool_http_message_route_registry_unregister_owner(
            &registry, &owner_a) != 64)
        goto cleanup;
    result = 0;

cleanup:
    (void)pkgtool_http_message_route_registry_release(&registry);
    return result;
}

/**
 * @brief Runs all HTTP message smoke checks.
 *
 * @return Returns 0 on success; 1 on failure.
 */
int main(void) {
    return test_get() || test_form_binding() || test_json_request() ||
           test_response() || test_format_recognition() ||
           test_relaxed_schema_contract() || test_route_dispatch() ||
           test_route_hash_index() || test_invalid_wire();
}
